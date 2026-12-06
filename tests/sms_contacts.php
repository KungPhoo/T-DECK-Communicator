<?php
require __DIR__.'/../core/phones.php';
require __DIR__.'/../core/render.php';
require __DIR__.'/../apps/contacts.app.php';
require __DIR__.'/../apps/sms.app.php';

function tr($text){return $text;}
function room_for($user,$app){return $user;}
function query($sql,$args){return $args[0]===1?[$GLOBALS['contact']]:[];}
function check($ok){if(!$ok){throw new RuntimeException('Unexpected SMS or contact result');}}

$card=[['tel',[],'text','555'],['TEL',[],'uri','tel:0049 (123)-45'],['tel',[],'text','+4912345']];
$contact=['title'=>'Alex','text'=>'Contact details','app_data'=>json_encode(['vcard'=>['vcard',$card]])];
$sms=['id'=>9,'title'=>'SMS +49 123.45','text'=>'Hello'];
$owner=['user_id'=>1];
check(apps\sms\messageTitle($owner,$sms)==='Alex');
check(apps\sms\messageTitle(['user_id'=>2],$sms)==='+4912345');
$nodes=[];
apps\sms\renderMessage($owner,$sms);
check($nodes===[['p','Hello'],['action',href('sms:+4912345','Reply')]]);
$nodes=[];
apps\sms\renderMessage(['user_id'=>2],$sms);
check(end($nodes)[1]['route']===['op'=>'open','room_id'=>2,'contact_sms'=>9]);
$nodes=[];
apps\contacts\renderMessage($owner,$contact);
check(count($nodes)===3 && $nodes[1][1]['device_uri']==='sms:555' && $nodes[2][1]['device_uri']==='sms:+4912345');
$nodes=[];
apps\sms\renderMessage($owner,['id'=>10,'title'=>'SMS Service','text'=>'Update']);
check($nodes===[['p','Update']]);
echo "SMS contact checks passed\n";
