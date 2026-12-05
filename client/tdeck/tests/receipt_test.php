<?php
// Exercise the real portal handler with in-memory storage and an accessible plain room.
require __DIR__.'/../../../core/views.php';
require __DIR__.'/../../../core/render.php';
$userId=3;$username='test';$format='native';$settings=[];$messages=[];
function tr($s){return $s;}
function field($name,$limit,$required=true){return $_POST[$name]??'';}
function number($name,$default=0,$max=2147483647){return (int)($_POST[$name]??$default);}
function room_access($id){return ['id'=>$id,'name'=>'Chat','role'=>'owner','app'=>$id===19?'sms':''];}
function demand($value,$reason,$code=400){if(!$value){throw new RuntimeException($reason,$code);}}
function system_id(){return 1;}
function room_for($user,$app){return $app==='sms'?19:9;}
function apps(){return [];}
function local_time($time){return $time;}
function scalar($sql,$args){return null;}
function setting($user,$key,$default){return $GLOBALS['settings'][$user][$key]??$default;}
function set_setting($user,$key,$value){$GLOBALS['settings'][$user][$key]=$value;}
function post_message($ctx,$user,$title,$body){$GLOBALS['messages'][]=[$user,$ctx['room_id'],$body];}
function query($sql,$args){return new class {function fetchAll(){return [];}};}
function check($v){if(!$v){throw new RuntimeException('Receipt check failed');}}
$id=str_repeat('a',32);
$_POST=['room_id'=>'5','title'=>'SMS','body'=>'Body','native_layout'=>'grid1','sms_receipt'=>$id];
for($i=0;$i<2;$i++){
    $nodes=[];portal('send');ob_start();render_native($nodes,30,40);$wire=ob_get_clean();
    check(str_contains($wire,"h\tsms_ack\t$id\x1d") && str_contains($wire,"h\tsms_receipts\t1\x1d"));
}
check(count($messages)===1);
$_POST['room_id']='6';try{portal('send');throw new Exception('Expected conflict');}
catch(RuntimeException $e){check($e->getCode()===409);}
unset($_POST['sms_receipt']);portal('send');check(count($messages)===2);
ob_start();native_inline(href('tel:+49123','Call'));$call=ob_get_clean();
check($call==="a\ttel:+49123\tCall\x1d");
$_POST['sms_receipt']=str_repeat('b',32);
$_POST['room_id']='19';
for($i=0;$i<2;$i++){
    $nodes=[];portal('sms_import');ob_start();render_native($nodes,30,40);$wire=ob_get_clean();
    check(str_contains($wire,"h\tdevice_sms_room\t19\x1d"));
    check(str_contains($wire,"h\tsms_ack\t".$_POST['sms_receipt']."\x1d"));
}
check(count($messages)===3 && $messages[2][1]===19);
$_POST['room_id']='5';
try {portal('sms_import');throw new Exception('Expected room denial');}
catch(RuntimeException $e){check($e->getCode()===403);}
echo "SMS receipt checks passed\n";
