<?php
declare(strict_types=1);
require __DIR__.'/../core/header.php';
require __DIR__.'/../core/render.php';
require __DIR__.'/../core/apps.php';
require __DIR__.'/../core/phones.php';
require __DIR__.'/../core/views.php';
require __DIR__.'/../core/authenticate.php';
require __DIR__.'/../core/images.php';

date_default_timezone_set('UTC');
umask(0077);
header('Cache-Control: no-store');
header('Referrer-Policy: no-referrer');
// TODO why? style-src 'unsafe-inline'
header("Content-Security-Policy: default-src 'none'; style-src 'self'; script-src 'self'; img-src 'self'; manifest-src 'self'; worker-src 'self'; connect-src 'self'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
header('X-Content-Type-Options: nosniff');
$nodes=[];$eventCount=0;
$format=$_GET['format']??$_POST['format']??'html';
$native=in_array($format,['native','md'],true);
$privateDir=getenv('COMMUNICATOR_PRIVATE')?:dirname(__DIR__).'/private';
function output(): void {
    global $nodes,$native;
    if($native)render_native($nodes,max(12,number('width',30,240)),max(4,number('height',40,160)));
    else render_html($nodes);
}
function json_reply(array $data): void {
    header('Content-Type: application/json; charset=UTF-8');
    echo json_encode($data,JSON_THROW_ON_ERROR|JSON_UNESCAPED_UNICODE);
}
try{
    demand(isset($_SERVER['HTTPS']) && !in_array(strtolower((string)$_SERVER['HTTPS']),['','off','0'],true),'HTTPS is required.',403);
    demand(PHP_VERSION_ID>=80300 && extension_loaded('mbstring') && extension_loaded('pdo_mysql'),'PHP 8.3+, mbstring and PDO MySQL are required.',503);
    demand(is_dir($privateDir) && is_writable($privateDir),'Configure a writable private directory.',503);
    demand(is_string($format) && in_array($format,['html','native','md'],true),'Unknown output format.');
    $method=$_SERVER['REQUEST_METHOD'];
    demand(in_array($method,['GET','POST'],true),'Method unavailable.',405);
    $route=[];
    if(isset($_POST['route'])){
        parse_str(field('route',4096),$route);
        $routed=array_intersect_key($route,array_flip(['op','room_id','message_id','page','term','thread','contact_sms','accounts','account']));
        if(isset($routed['room_id']) && !isset($routed['message_id']))unset($_POST['message_id']);
        $_POST=$routed+$_POST;
    }
    $op=$method==='GET'?'open':(field('op',80,false)?:'open');
    $login=$op==='login';
    $poll=$op==='status';
    $lock=fopen("$privateDir/request.lock",'c');
    if(!$lock || !flock($lock,$poll?LOCK_SH:LOCK_EX))throw new RuntimeException('Lock unavailable.');
    if(!is_file("$privateDir/config.php")){
        require __DIR__.'/../core/install.php';
        install($op);output();return;
    }
    if($method==='GET' && ($native || !isset($_COOKIE['communicator_session']))){demand(!isset($_GET['image']),'Sign in required.',401);login_form();output();return;}
    $config=require "$privateDir/config.php";
    if($op==='login'){
        [$session,$token]=start_login($native?'native':'browser');
        if($native){json_reply(['bearer'=>$token,'expires'=>$session['until']]);return;}
        $op='open';
    }else [$session,$token]=authenticate($method==='GET');
    if($session['mode']==='browser' && ($login || ($method==='POST' && !isset($_COOKIE['communicator_session']) && !in_array($op,['sync','status','logout'],true))))browser_cookie($token,$session['until']);
    $userId=$session['id'];$username=$session['username'];
    if($native)header('X-Communicator-User-Id: '.$userId);
    if($op==='logout'){
        unlink("$privateDir/session-".hash('sha256',$token));
        if(!$native)browser_cookie('',time()-3600);
        if($native){http_response_code(204);return;}
        login_form();output();return;
    }
    if($poll){
        require_once __DIR__.'/../core/status.php';
        poll_status($privateDir,$userId);
        return;
    }
    demand(scalar("SELECT enabled FROM users WHERE id=? AND type='user'",[$userId]),'Account unavailable.',403);
    if($method==='GET' && isset($_GET['image'])){
        demand(!$native && $session['mode']==='browser','Image unavailable.',403);
        $id=filter_var($_GET['image'],FILTER_VALIDATE_INT,['options'=>['min_range'=>1]]);
        demand($id!==false,'Image unavailable.',404);
        serve_image(message_access($id));
        return;
    }
    if($op==='contact_vcf'){
        demand(!$native && isset(apps()['contacts']),'Contact download unavailable.',403);
        $contact=message_access(number('message_id'));
        demand(room_access($contact['room_id'])['app']==='contacts','Choose a contact.',404);
        $vcard=hook('contacts','exportVcf',$contact);
        header('Content-Type: text/vcard; charset=UTF-8');
        header('Content-Disposition: attachment; filename="contact-'.(int)$contact['id'].'.vcf"');
        echo $vcard;
        return;
    }
    if($op==='phone_contacts'){
        $withFavorites=field('favorites',1,false)==='1';
        $contacts=$withFavorites?contact_download_rows($userId):contact_names($userId);
        $offset=number('offset');
        $version=hash('sha256',json_encode($contacts,JSON_THROW_ON_ERROR));
        demand($offset<=count($contacts) && (!$offset || field('version',64)===$version),'Contacts changed. Download again.',409);
        $rows=array_slice($contacts,$offset,48,true);
        if($withFavorites){
            $rows=array_values($rows);
        }else{
            $rows=array_map(static fn($phone,$name)=>[(string)$phone,$name],array_keys($rows),array_values($rows));
        }
        json_reply(['contacts'=>$rows,'version'=>$version,'total'=>count($contacts)]);
        return;
    }
    if(is_file("$privateDir/dirty"))rebuild_cache();
    // Room navigation only invokes read-only rendering hooks.
    $refreshCache=$op!=='open';
    if($refreshCache)write_private('dirty','1');
    db()->beginTransaction();
    if($op==='sync'){
        $unread=synchronize($userId,$format);
        db()->commit();rebuild_cache();
        json_reply(['revision'=>file_get_contents("$privateDir/$userId.rev"),'unread'=>$unread,
                    'next_event_at'=>(int)file_get_contents("$privateDir/$userId.event")]);return;
    }
    if($session['mode']==='browser'){hidden_input('session',$token);hidden_input('csrf',$session['csrf']);}
    if($native)hidden_input('format','native');
    portal($op);
    ob_start();
    try{output();$body=ob_get_clean();}catch(Throwable $err){ob_end_clean();throw $err;}
    db()->commit();
    unset($pendingImage); // Image is now referenced by a committed message.
    if($refreshCache)rebuild_cache();
    if(isset($welcome)){
        [$email,$name,$initial]=$welcome;
        $mailBody=tr('Your username is').' '.$name;
        if($initial!==null){
            $mailBody.="\n".tr('Initial password').': '.$initial;
        }
        try{$sent=function_exists('mail') && mail($email,tr('Communicator account'),$mailBody);}
        catch(Throwable){$sent=false;}
        if(!$sent){
            $nodes=[];group('Account created');p(tr('The welcome email could not be sent.'));login_form();output();return;
        }
    }
    echo $body;
}catch(Throwable $e){
    if(isset($config)){try{if(db()->inTransaction())db()->rollBack();}catch(Throwable){}}
    if(isset($pendingImage) && is_file($pendingImage))unlink($pendingImage);
    $known=$e instanceof RequestError;
    
    ini_set("display_errors", 0);
    http_response_code($known?$e->getCode():500);
    ini_set("display_errors", 1);

    if(!$known)error_log('Communicator: '.get_class($e).' at '.basename($e->getFile()).':'.$e->getLine());
    $nodes=[];group('Request failed');p($known?$e->getMessage():tr('Server error. Check the server log and database configuration.'));
    if(isset($session,$token) && $session['mode']==='browser'){hidden_input('session',$token);hidden_input('csrf',$session['csrf']);action('open','Home');}
    elseif(!$native){if(isset($_COOKIE['communicator_session']) && !isset($session))browser_cookie('',time()-3600);login_form();}
    if($native)render_native($nodes,30,40);else render_html($nodes);
}

