<?php
function password_field(string $key): string {
    $value=$_POST[$key]??null;
    unset($_POST[$key]);
    demand(is_string($value) && strlen($value)<=1024,'Invalid password.');
    return $value;
}
function start_login(string $mode): array {
    global $privateDir;
    $name=field('user',64);$password=password_field('password');
    $row=first("SELECT * FROM users WHERE username=? AND type='user' AND enabled=1",[$name]);
    demand($row && password_verify($password,$row['password_hash']),'Login failed.',401);
    $token=bin2hex(random_bytes(32));
    $session=['id'=>(int)$row['id'],'username'=>$row['username'],'mode'=>$mode,'csrf'=>bin2hex(random_bytes(24)),'until'=>time()+($mode==='native'?2592000:43200)];
    write_private('session-'.hash('sha256',$token),json_encode($session,JSON_THROW_ON_ERROR));
    foreach(glob("$privateDir/session-*") as $path)if(filemtime($path)<time()-2592000)unlink($path);
    return [$session,$token];
}
function browser_cookie(string $token, int $expires): void {
    $path=rtrim(str_replace('\\','/',dirname($_SERVER['SCRIPT_NAME']??'/index.php')),'/').'/';
    setcookie('communicator_session',$token,[
        'expires'=>$expires,'path'=>$path,'secure'=>true,'httponly'=>true,'samesite'=>'Strict'
    ]);
}
function authenticate(bool $browserGet=false): array {
    global $privateDir;
    $auth=$_SERVER['HTTP_AUTHORIZATION']??'';
    if($auth==='')$auth=$_SERVER['REDIRECT_HTTP_AUTHORIZATION']??'';
    // Some CGI deployments omit Authorization. Native clients can also use the POST body.
    if(isset($_POST['bearer']) && !preg_match('/^Bearer\b/i',$auth)){
        demand(is_string($_POST['bearer']),'Invalid bearer token.',401);
        $auth='Bearer '.$_POST['bearer'];
    }
    unset($_POST['bearer']);
    $native=$auth!=='';
    if($native){
        demand(preg_match('/^Bearer ([a-f0-9]{64})$/iD',$auth,$m),'Invalid bearer token.',401);
        $token=$m[1];
    }else $token=$browserGet?($_COOKIE['communicator_session']??''):($_POST['session']??'');
    demand(is_string($token) && preg_match('/^[a-f0-9]{64}$/D',$token),'Sign in required.',401);
    $path="$privateDir/session-".hash('sha256',$token);
    $s=is_file($path)?json_decode(file_get_contents($path),true):null;
    demand($s && $s['until']>=time() && $s['mode']===($native?'native':'browser'),'Session expired. Sign in again.',401);
    if(!$native && !$browserGet)demand(is_string($_POST['csrf']??null) && hash_equals($s['csrf'],$_POST['csrf']),'Invalid form token.',403);
    return [$s,$token];
}
function login_form(): void {
    group('Sign in');line_input('user','Username');control('password','password',tr('Password'));action('login','Sign in');
}

