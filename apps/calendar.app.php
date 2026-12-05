<?php
namespace apps\calendar;
function renderRoomHeader($ctx){
    $now=new \DateTimeImmutable('now',\zone());
    $month=\field('month',7,false)?:$now->format('Y-m');
    \demand(preg_match('/^[1-9]\d{3}-(0[1-9]|1[0-2])$/D',$month),'Enter month as YYYY-MM.');
    $first=new \DateTimeImmutable($month.'-01',\zone());
    $utc=new \DateTimeZone('UTC');
    $end=$first->modify('+1 month');
    $days=[];
    foreach(\query('SELECT event_at FROM messages WHERE room_id=? AND event_at>=? AND event_at<?',[$ctx['room_id'],$first->setTimezone($utc)->format('Y-m-d H:i:s'),$end->setTimezone($utc)->format('Y-m-d H:i:s')]) as $r)$days[(int)\local_time($r['event_at'],'j')]=true;

    \p(\b('=='.$month.'=='));
    if($ctx['format']==='html'){
        $rows=[['Mo','Tu','We','Th','Fr','Sa','Su']];
        $cells=array_fill(0,(int)$first->format('N')-1,'    ');
        for($d=1;$d<=(int)$first->format('t');$d++){
            $day=sprintf('%2d',$d);
            $cell=isset($days[$d])?'['.$day.']':' '.$day.' ';
            if($now->format('Y-m')===$month && $d==(int)$now->format('j'))$cell=':'.trim($cell).':';
            $cells[]=$cell;
        }
        \table(array_merge($rows,array_chunk($cells,7)));
    }else{
        render_native_month($first,$now,$days,
        \number('width',30,240));
    }
    \line_input('month','Month to show (YYYY-MM)',$month);
    \action('app.month','Show');

    \group("New Appointment");
    \date_input('date','Reminder date',$now->format('Y-m-d'));\time_input('time','Local time');
    \line_input('title','Title');
    \text_input('body','Appointment details');
    \action('app.add','Create event');

    \group("Events");
}
function render_native_month($first,$now,array $days,int $width): void {
    $weekdays=['Mo','Tu','We','Th','Fr','Sa','Su'];
    $offset=(int)$first->format('N')-1;
    $today=$first->format('Y-m')===$now->format('Y-m')?(int)$now->format('j'):0;
    $grid=$width>=28;
    $lines=[];
    $week=str_repeat('    ',$offset);
    if($grid)$lines[]=implode('  ',$weekdays);
    for($day=1;$day<=(int)$first->format('t');$day++){
        $weekday=($offset+$day-1)%7;
        $cell=sprintf('%2d%s%s',$day,$day===$today?'*':' ',isset($days[$day])?'+':' ');
        if($grid){
            $week.=$cell;
            if($weekday===6){$lines[]=rtrim($week);$week='';}
        }else{
            $lines[]=rtrim($weekdays[$weekday].' '.$cell);
        }
    }
    if($grid && $week!=='')$lines[]=rtrim($week);
    \pre(implode("\n",$lines));
    if($today)\p(\tr('* Today'));
    if($days)\p(\tr('+ Event'));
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
