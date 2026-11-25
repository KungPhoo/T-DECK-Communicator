<?php
namespace apps\contacts;
function renderRoomHeader($ctx){
    \line_input('fn','Full name');\line_input('tel','Phone');\line_input('email','Email');\line_input('org','Organization');
    \text_input('note','Note');\line_input('linked_user','Communicator username (optional)');\action('app.add','Add contact');
}
function handleEvent($ctx,$e){
    if($e['type']!=='action')return;
    \demand($e['trigger']==='app.add' && !$e['message_id'],'Unknown contact action.');
    $name=\field('fn',160);$user=\field('linked_user',64,false);
    $linked=$user?\scalar("SELECT id FROM users WHERE username=? AND enabled=1 AND type='user'",[$user]):null;
    \demand(!$user || $linked,'Unknown linked user.');
    $card=[['version',new \stdClass(),'text','4.0'],['fn',new \stdClass(),'text',$name]];
    $lines=[];
    foreach(['tel','email','org','note'] as $key){
        $v=\field($key,1000,false);
        if($v!==''){$card[]=[$key,new \stdClass(),'text',$v];$lines[]=strtoupper($key).' · '.$v;}
    }
    \post_message($ctx,$ctx['user_id'],$name,implode("\n",$lines),['vcard'=>['vcard',$card],'user_id'=>$linked]);
}
