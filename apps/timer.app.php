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
    if($e['trigger']==='app.restart'){
        \demand($e['message_id'],'Choose a timer.');
        $timer=\message_access($e['message_id']);
        $seconds=timer_duration($ctx,$timer);
        \demand($seconds>0,'Timer restart unavailable.',403);
        $due=gmdate('Y-m-d H:i:s',time()+$seconds);
        \query('UPDATE messages SET event_at=?,event_done_at=NULL,last_changed_at=UTC_TIMESTAMP(6) WHERE id=?',
            [$due,$timer['id']]);
        return;
    }
    \demand($e['trigger']==='app.start' && !$e['message_id'],'Unknown timer action.');
    $s=\field('duration',8);
    \demand(preg_match('/^(\d{2,4}):([0-5]\d)$/D',$s,$match),'Enter a duration in HH:MM.');
    $seconds=((int)$match[1]*60+(int)$match[2])*60;
    \demand($seconds>0,'Enter a positive duration.');
    $label=\field('label',160,false)?:\tr('Timer').' '.$s;
    \post_message($ctx,$ctx['user_id'],$label,$s,['duration'=>$seconds],gmdate('Y-m-d H:i:s',time()+$seconds));
}
function getMessageActions($ctx,$m): array {
    $actions=[];
    if(timer_duration($ctx,$m)>0){
        $actions['app.restart']=\tr('Restart timer');
    }
    if($m['event_at'] && !$m['event_done_at'] && $m['sender_id']==$ctx['user_id']){
        $actions['app.cancel']=\tr('Cancel timer');
    }
    return $actions;
}

function timer_duration($ctx,$m): int {
    if($m['sender_id']!=$ctx['user_id'] || $m['room_id']!=$ctx['room_id']){
        return 0;
    }
    $data=json_decode($m['app_data'],true);
    $seconds=$data['duration']??0;
    return is_int($seconds) && $seconds>0 && $seconds<10000*3600?$seconds:0;
}
