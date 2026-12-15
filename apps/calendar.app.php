<?php
namespace apps\calendar;
function renderRoomHeader($ctx){
    $now=new \DateTimeImmutable('now',\zone());
    $selected=\field('month',10,false)?:$now->format('Y-m-d');
    if(preg_match('/^[1-9]\d{3}-\d{2}$/D',$selected)){
        $selected.='-01';
    }
    $date=\DateTimeImmutable::createFromFormat('!Y-m-d',$selected,\zone());
    \demand($date && $date->format('Y-m-d')===$selected,'Enter a valid calendar date.');
    $month=$date->format('Y-m');
    $first=new \DateTimeImmutable($month.'-01',\zone());
    $utc=new \DateTimeZone('UTC');
    $end=$first->modify('+1 month');
    $days=[]; // events available at day[$d]
    foreach(\query('SELECT event_at FROM messages WHERE room_id=? AND event_at>=? AND event_at<?',[$ctx['room_id'],$first->setTimezone($utc)->format('Y-m-d H:i:s'),$end->setTimezone($utc)->format('Y-m-d H:i:s')]) as $r){
        $days[(int)\local_time($r['event_at'],'j')]=true;
    }

    \p(\b('=='.$month.'=='));

    $rows=[['Mo','Tu','We','Th','Fr','Sa','Su']];
    $cells=array_fill(0,(int)$first->format('N')-1,'    ');
    for($d=1;$d<=(int)$first->format('t');$d++){
        $day='';
        if($now->format('Y-m')===$month && $d==(int)$now->format('j')){
            $day=sprintf('%2d',$d);
        }else{
            $circledDays = [1=>
            '①', '②', '③', '④', '⑤', '⑥', '⑦', 
            '⑧', '⑨', '⑩', '⑪', '⑫', '⑬', '⑭', 
            '⑮', '⑯', '⑰', '⑱', '⑲', '⑳', '㉑',
            '㉒','㉓','㉔','㉕','㉖','㉗','㉘',
            '㉙','㉚','㉛'];
            $day = $circledDays[$d] ?? '*';
            // $day=':'.trim($day).':';
        }
        $cell=isset($days[$d])?$day.'🔔':$day;
        $cells[]=$cell;
    }
    \table(array_merge($rows,array_chunk($cells,7)));

    \date_input('month','Date to show',$selected);
    \action('app.month','Show');

    \group("New Appointment");
    eventFields($selected,'');
    \action('app.add','Create event');

    \group("Events");
}

function handleEvent($ctx,$e){
    if($e['type']==='scheduled'){\reminder($ctx,$e);return;}
    if($e['type']!=='action' || $e['trigger']==='app.month')return;
    \demand($e['trigger']==='app.add' && !$e['message_id'],'Unknown calendar action.');
    $utc=eventTime();
    \post_message($ctx,$ctx['user_id'],\field('title',200),\field('body',32000,false),['due_utc'=>$utc],$utc);
}

function eventFields($date,$time,$m=[]){
    if($date!==null){
        \date_input('date','Reminder date',$date);
        \time_input('time','Local time',$time);
    }
    \line_input('title','Title',$m['title']??'');
    \text_input('body','Appointment details',$m['text']??'');
}

function eventTime(?string $original=null): string {
    $s=\field('date',10).' '.\field('time',5);
    // Keep the exact instant for unchanged times, including the repeated hour at DST end.
    if($original!==null && $s===\local_time($original)){
        return $original;
    }
    $when=\DateTimeImmutable::createFromFormat('!Y-m-d H:i',$s,\zone());
    \demand($when && $when->format('Y-m-d H:i')===$s && $when->getTimestamp()>time(),'Enter a valid future local time.');
    return gmdate('Y-m-d H:i:s',$when->getTimestamp());
}

function editLabel($ctx,$m): ?string {
    return $m['event_at']!==null?'Edit event':null;
}

function renderEditForm($ctx,$m){
    \group(editLabel($ctx,$m));
    \hidden_input('event_version',$m['last_changed_at']);
    if($m['event_done_at']!==null){
        \p(\tr('Reminder sent').' · '.\local_time($m['event_at']));
        eventFields(null,null,$m);
    }else{
        eventFields(\local_time($m['event_at'],'Y-m-d'),\local_time($m['event_at'],'H:i'),$m);
    }
}

function editMessage($ctx,$m){
    \demand(\field('event_version',26)===$m['last_changed_at'],'Event changed. Reopen it before editing.',409);
    $utc=$m['event_at'];
    if($m['event_done_at']===null){
        $utc=eventTime($utc);
    }else{
        \demand(!isset($_POST['date']) && !isset($_POST['time']),'Reminder already sent. Reopen the event.',409);
    }
    $data=json_decode($m['app_data'],true,512,JSON_THROW_ON_ERROR);
    $data['due_utc']=$utc;
    \query('UPDATE messages SET title=?,text=?,event_at=?,app_data=?,last_changed_at=UTC_TIMESTAMP(6) WHERE id=?',
        [\field('title',200),\field('body',32000,false),$utc,json_encode($data,JSON_THROW_ON_ERROR),$m['id']]);
}
