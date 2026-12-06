<?php
function dial_number(string $value): string {
    $digits=str_replace([' ','(',')','-','.'],'',preg_replace('/^tel:/i','',trim($value)));
    $digits=preg_replace('/^00/','+',$digits);
    return preg_match('/^\+?[0-9]{1,32}$/D',$digits)?$digits:'';
}
function contact_numbers(array $message): array {
    $data=json_decode($message['app_data']??'{}',true);
    $phones=[];
    foreach($data['vcard'][1]??[] as $property){
        if(strtolower($property[0]??'')==='tel' && is_string($property[3]??null)){
            $phone=dial_number($property[3]);
            if($phone!==''){
                $phones[]=$phone;
            }
        }
    }
    return array_unique($phones);
}
function contact_names(int $user): array {
    static $cache=[];
    if(!isset($cache[$user])){
        $names=[];
        foreach(query('SELECT title,app_data FROM messages WHERE room_id=? ORDER BY id',[room_for($user,'contacts')]) as $card){
            foreach(contact_numbers($card) as $phone){
                $names[$phone]??=$card['title'];
            }
        }
        $cache[$user]=$names;
    }
    return $cache[$user];
}
function sms_sender(array $message): string {
    $raw=trim(preg_replace('/^SMS /','',$message['title']));
    $phone=dial_number($raw);
    return $phone!==''?$phone:$raw;
}
