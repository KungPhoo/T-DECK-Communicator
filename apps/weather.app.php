<?php
namespace apps\weather;

require_once __DIR__.'/geolocation.php';

function renderRoomHeader($ctx): void {}

function renderRoomFooter($ctx): void {
    \group(tr('Add Place'));
    \line_input('city','City');
    \action('app.add',tr('Add'));
}

function handleEvent($ctx,$event): void {
    if($event['type']!=='action'){
        return;
    }
    \demand($event['trigger']==='app.add' && !$event['message_id'],'Unknown weather action.');
    $city=\find_city(\field('city',200));
    \demand($city,'City not found.');
    \post_message($ctx,$ctx['user_id'],$city['name'],'',[
        'lat'=>$city['latitude'],
        'lon'=>$city['longitude'],
    ]);
}

function renderMessage($ctx,$message): void {
    $location=json_decode($message['app_data'],true);
    $lat=$location['lat']??null;
    $lon=$location['lon']??null;
    if(!is_numeric($lat) || !is_numeric($lon) || abs($lat)>90 || abs($lon)>180){
        \p(\tr('City coordinates unavailable.'));
        return;
    }

    $now=new \DateTimeImmutable('now',\zone());
    $hour=(intdiv($now->getTimestamp()+3599,3600))*3600;
    $tomorrow=$now->setTime(0,0)->modify('+1 day');
    $end=$tomorrow->modify('+7 days');
    $weather=fetchForecast((float)$lat,(float)$lon,$hour,$end->getTimestamp());
    if(!$weather){
        \p(\tr('Forecast unavailable from Bright Sky.'));
        return;
    }

    \p(\b(\tr('🕛 Next 16 hours')));
    // The T-DECK gives table columns equal widths. Use compact time and
    // date labels and put the icon beside the rain chance.
    $columns=[' ',\tr('°C'),\tr('km/h'),\tr('%')];
    $rows=[array_merge([tr('Time')],$columns)];
    for($i=0;$i<4;$i++){
        $start=$hour+$i*14400; // 4h. 3h=10800;
        $label=$now->setTimestamp($start)->format('H');
        $rows[]=forecastRow($weather,$label,$start,$start+10800);
    }
    \table($rows);

    \p(\b(\tr('📆 Next 7 days')));
    $rows=[array_merge([tr('Date')],$columns)];
    for($day=$tomorrow;$day<$end;$day=$next){
        $next=$day->modify('+1 day');
        $rows[]=forecastRow($weather,$day->format('d.m'),$day->getTimestamp(),$next->getTimestamp());
    }
    \table($rows);
    // \p(\tr('Rain shows peak hourly chance.'));

    \p(\b(\tr('Sun')));
    $sun = date_sun_info($now->setTime(12,0)->getTimestamp(), $lat, $lon);
    $sunrise = \local_time(gmdate('Y-m-d H:i:s', $sun['sunrise']), "H:i");
    $sunset  = \local_time(gmdate('Y-m-d H:i:s', $sun['sunset'] ), "H:i");
    \p($sunrise . ' - ' . $sunset);
}
function fetchForecast(float $lat,float $lon,int $start,int $end): array {
    $query=http_build_query([
        'lat'=>$lat,
        'lon'=>$lon,
        'date'=>gmdate(DATE_ATOM,$start),
        'last_date'=>gmdate(DATE_ATOM,$end),
        'units'=>'dwd',
    ],'','&',PHP_QUERY_RFC3986);
    $context=stream_context_create(['http'=>[
        'timeout'=>4,
        'follow_location'=>0,
        'header'=>"Accept: application/json\r\nConnection: close\r\n",
    ]]);
    $json=@file_get_contents('https://api.brightsky.dev/weather?'.$query,false,$context,0,524288);
    $data=$json===false?null:json_decode($json,true);
    if(!is_array($data['weather']??null)){
        return [];
    }
    $hours=[];
    foreach($data['weather'] as $record){
        $stamp=$record['timestamp']??null;
        $time=is_string($stamp)?strtotime($stamp):false;
        if($time!==false && $time>=$start && $time<$end){
            $hours[$time]=$record;
        }
    }
    ksort($hours);
    return $hours;
}

function forecastRow(array $weather,string $label,int $start,int $end): array {
    $temperatures=$rain=$wind=$icons=[];
    foreach($weather as $stamp=>$hour){
        if($stamp<$start || $stamp>=$end){
            continue;
        }
        if(is_numeric($hour['temperature']??null)){
            $temperatures[]=$hour['temperature'];
        }
        if(is_numeric($hour['precipitation_probability']??null)){
            $rain[]=$hour['precipitation_probability'];
        }
        if(is_numeric($hour['wind_speed']??null)){
            $wind[]=$hour['wind_speed'];
        }
        $icon=weatherIcon($hour['icon']??'');
        if($icon!=='?'){
            $icons[$icon]=($icons[$icon]??0)+1;
        }
    }
    arsort($icons);
    $low=$temperatures?sprintf('%.0f',min($temperatures)):'–';
    $high=$temperatures?sprintf('%.0f',max($temperatures)):'–';
    $chance=$rain?sprintf('%.0f',max($rain)):'–';
    $speed=$wind?sprintf('%.0f',max($wind)):'–';
    $icon=array_key_first($icons)??'?';
    return [$label,$icon,$low.'/'.$high,$speed,$chance];
}

function weatherIcon(string $icon): string {
    return match($icon){
        'clear-day'=>'☀',
        'clear-night'=>'☾',
        'partly-cloudy-day','partly-cloudy-night'=>'⛅',
        'cloudy'=>'☁',
        'rain'=>'☔',
        'sleet'=>'🌨',
        'snow'=>'⛄', // ❄
        'fog'=>'≋',
        'wind'=>'🪁', // 🌬 🍃 
        'thunderstorm'=>'⚡',
        'hail'=>'⛈',
        default=>'?',
    };
}

