<?php
namespace apps\timer;
function renderRoomHeader($ctx){
    \line_input('duration','Duration (HH:MM)','00:05');
    \line_input('label','Reminder (optional)');
    \action('app.start','Start timer');
    \p(\hr());
    \room_link(\tr('Events'), \room_for($ctx['user_id'],'events'));
    \group('Timers');
}
function handleEvent($ctx,$e){
    if($e['type']==='scheduled'){\reminder($ctx,$e);return;}
    if($e['type']!=='action')return;
    if($e['trigger']==='app.cancel'){\query('UPDATE messages SET event_at=NULL WHERE id=? AND event_done_at IS NULL',[$e['message_id']]);return;}
    \demand($e['trigger']==='app.start' && !$e['message_id'],'Unknown timer action.');
    $s=\field('duration',8);
    \demand(preg_match('/^(\d{2,4}):([0-5]\d)$/D',$s,$match),'Enter a duration in HH:MM.');
    $seconds=((int)$match[1]*60+(int)$match[2])*60;
    \demand($seconds>0,'Enter a positive duration.');
    $label=\field('label',160,false)?:\tr('Timer').' '.$s;
    \post_message($ctx,$ctx['user_id'],$label,$s,['duration'=>$seconds],gmdate('Y-m-d H:i:s',time()+$seconds));
}
function getMessageActions($ctx,$m): array {
    return $m['event_at'] && !$m['event_done_at'] && $m['sender_id']==$ctx['user_id']?['app.cancel'=>\tr('Cancel timer')]:[];
}
