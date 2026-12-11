<?php
require __DIR__.'/../core/render.php';
require __DIR__.'/../core/views.php';
require __DIR__.'/../core/apps.php';
require __DIR__.'/../apps/calendar.app.php';

function tr($s){return $s;}
function zone(){return new DateTimeZone('Europe/Berlin');}
function local_time($utc,$format='Y-m-d H:i'){
    return (new DateTimeImmutable($utc,new DateTimeZone('UTC')))->setTimezone(zone())->format($format);
}
function demand($ok,$message,$code=400){
    if(!$ok){throw new RuntimeException($message,$code);}
}
function field($name,$limit,$required=true){
    $s=$_POST[$name]??'';
    demand((!$required || $s!=='') && strlen($s)<=$limit,'Invalid field');
    return $s;
}
function query($sql,$args){
    if(str_starts_with($sql,'UPDATE messages')){
        $GLOBALS['update']=$args;
    }
    return [];
}
function check($ok){
    if(!$ok){throw new LogicException('Calendar check failed');}
}
function rejected($ctx,$m,$code){
    try{
        apps\calendar\editMessage($ctx,$m);
    }catch(RuntimeException $e){
        check($e->getCode()===$code);
        return;
    }
    throw new LogicException('Unexpected edit');
}

$ctx=['user_id'=>1,'app'=>'calendar','room_id'=>3];
$m=['id'=>9,'sender_id'=>1,'event_at'=>'2099-01-02 23:30:00','event_done_at'=>null,
    'last_changed_at'=>'2026-01-01 10:00:00.123456','title'=>'Visit','text'=>'Office','app_data'=>'{"other":1}'];
check(message_edit_label($ctx,$m)==='Edit event');
check(message_edit_label(['user_id'=>2]+$ctx,$m)===null);
check(message_edit_label($ctx,['event_at'=>null]+$m)===null);
check(message_edit_label(['app'=>'']+$ctx,$m)==='Edit message');
$nodes=[];
apps\calendar\renderEditForm($ctx,$m);
ob_start();
render_native($nodes,30,40);
$native=ob_get_clean();
check(str_contains($native,"d\tReminder date\tdate\t2099-01-03"));
check(str_contains($native,"t\tLocal time\ttime\t00:30"));
ob_start();
render_html($nodes);
$html=ob_get_clean();
check(str_contains($html,'Visit') && str_contains($html,'Office') && str_contains($html,$m['last_changed_at']));
$_POST=['event_version'=>$m['last_changed_at'],'date'=>'2099-07-01','time'=>'10:30','title'=>'Moved','body'=>'Home'];
apps\calendar\editMessage($ctx,$m);
check($update===['Moved','Home','2099-07-01 08:30:00','{"other":1,"due_utc":"2099-07-01 08:30:00"}',9]);
rejected($ctx,['last_changed_at'=>'changed']+$m,409);
$_POST['date']='2099-02-30';
rejected($ctx,$m,400);
$_POST['date']='2000-01-01';
rejected($ctx,$m,400);
$m['event_done_at']=$m['event_at'];
rejected($ctx,$m,409);
unset($_POST['date'],$_POST['time']);
apps\calendar\editMessage($ctx,$m);
check($update[2]===$m['event_at']);
$nodes=[];
$_POST=['month'=>'2099-07-12'];
apps\calendar\renderRoomHeader($ctx);
$defaults=[];
foreach($nodes as [$type,$v]){
    if($type==='input'){
        $defaults[$v['name']]=$v['default'];
    }
}
check($defaults['month']==='2099-07-12' && $defaults['date']==='2099-07-12');
echo "Calendar checks passed\n";
