<?php
namespace apps\calendar;
function renderRoomHeader($ctx){
    // $now=new \DateTimeImmutable('now',\zone());
    // $date = \field('month', 10, false) ?: $now->format('Y-m-d');
    // $month=\field('month',7,false)?:$now->format('Y-m');
    // \demand(preg_match('/^[1-9]\d{3}-(0[1-9]|1[0-2])$/D',$month),'Enter month as YYYY-MM.');
    $now = new \DateTimeImmutable('now', \zone());
    $date = \field('month', 10, false) ?: $now->format('Y-m-d');

    $selected = \DateTimeImmutable::createFromFormat('!Y-m-d', $date, \zone());
    \demand($selected && $selected->format('Y-m-d') === $date, 'Invalid date.');

    $month = $selected->format('Y-m');
    $first = $selected->modify('first day of this month');


    $first=new \DateTimeImmutable($month.'-01',\zone());
    $utc=new \DateTimeZone('UTC');
    $end=$first->modify('+1 month');
    $days=[]; // events available at day[$d]
    foreach(\query('SELECT event_at FROM messages WHERE room_id=? AND event_at>=? AND event_at<?',[$ctx['room_id'],$first->setTimezone($utc)->format('Y-m-d H:i:s'),$end->setTimezone($utc)->format('Y-m-d H:i:s')]) as $r)$days[(int)\local_time($r['event_at'],'j')]=true;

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

    // \line_input('month','Month to show (YYYY-MM)',$month);
    \date_input('month', 'Month to show', $date);
    \action('app.month','Show');

    \group("New Appointment");
    // \date_input('date','Reminder date',$now->format('Y-m-d'));\time_input('time','Local time');
    \date_input('date','Reminder date',$date);\time_input('time','Local time');
    \line_input('title','Title');
    \text_input('body','Appointment details');
    \action('app.add','Create event');

    \group("Events");
}

function handleEvent($ctx,$e){
    if($e['type']==='scheduled'){\reminder($ctx,$e);return;}
    if($e['type']!=='action' || $e['trigger']==='app.month')return;
    \demand($e['trigger']==='app.add' && !$e['message_id'],'Unknown calendar action.');
    $s=\field('date',10).' '.\field('time',5);
    $when=\DateTimeImmutable::createFromFormat('!Y-m-d H:i',$s,\zone());
    \demand($when && $when->format('Y-m-d H:i')===$s && $when->getTimestamp()>time(),'Enter a valid future local time.');
    $utc=gmdate('Y-m-d H:i:s',$when->getTimestamp());
    \post_message($ctx,$ctx['user_id'],\field('title',200),\field('body',32000,false),['due_utc'=>$utc],$utc);
}
