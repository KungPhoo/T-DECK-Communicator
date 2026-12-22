<?php
namespace apps\contacts;

function renderRoomHeader($ctx){
    if(($ctx['format']??'')==='html'){
        \group('Import vCards');
        \control('file','vcf',\tr('vCard file'),'.vcf,text/vcard');
        \action('app.import','Import VCF');
        \group('Contacts');
    }
}
function renderRoomFooter($ctx){
    $phone='';
    if($source=\number('contact_sms')){
        $sms=\first('SELECT title FROM messages WHERE room_id=? AND id=?',[\room_for($ctx['user_id'],'sms'),$source]);
        if($sms){
            $phone=\dial_number(\sms_sender($sms));
        }
    }

    \group("Add new Contact");
    \line_input('fn','Full name');\line_input('tel','Phone',$phone);
    \line_input('email','Email');
    \line_input('org','Organization');
    \text_input('note','Note');
    \user_input('linked_user','Communicator username (optional)','contact');
    \action('app.add','Add contact');
}
function handleEvent($ctx,$e){
    if($e['type']!=='action')return;
    if($e['trigger']==='app.import'){
        \demand(($ctx['format']??'')==='html' && !$e['message_id'],'Contact import unavailable.',403);
        importVcf($ctx);
        return;
    }
    \demand($e['trigger']==='app.add' && !$e['message_id'],'Unknown contact action.');
    $name=\field('fn',160);$user=\field('linked_user',64,false);
    $linked=$user?\scalar("SELECT id FROM users WHERE username=? AND enabled=1 AND type='user'",[$user]):null;
    \demand(!$user || $linked,'Unknown linked user.');
    $card=[['version',new \stdClass(),'text','4.0'],['fn',new \stdClass(),'text',$name]];
    $lines=[];
    foreach(['tel','email','org','note'] as $key){
        $v=\field($key,1000,false);
        if($v!==''){$card[]=[$key,new \stdClass(),'text',$v];$lines[]=strtoupper($key).'·'.$v;}
    }
    \post_message($ctx,$ctx['user_id'],$name,implode("\n",$lines),['vcard'=>['vcard',$card],'user_id'=>$linked]);
}

function renderMessage($ctx,$m){
    \p($m['text']);
    foreach(\contact_numbers($m) as $number){
        // .' · '.$number
        \node('action',\href('tel:'.$number,\tr(' 📞Call')));
        \node('action',\href('sms:'.$number,\tr(' 🗩Send SMS')));
    }
    if(($ctx['format']??'')==='html'){
        \action('contact_vcf','Download VCF');
    }
}

const VCF_UPLOAD_LIMIT=512*1024;
const VCF_CARD_LIMIT=100;

function importVcf($ctx): void {
    $file=$_FILES['vcf']??[];
    $error=$file['error']??UPLOAD_ERR_NO_FILE;
    \demand($error!==UPLOAD_ERR_NO_FILE,'Choose a VCF file.');
    \demand($error!==UPLOAD_ERR_INI_SIZE && $error!==UPLOAD_ERR_FORM_SIZE,'VCF file is too large.',413);
    \demand($error===UPLOAD_ERR_OK && is_uploaded_file($file['tmp_name']),'VCF upload failed.');
    $contents=file_get_contents($file['tmp_name'],false,null,0,VCF_UPLOAD_LIMIT+1);
    \demand($contents!==false,'Cannot read the VCF file.');
    \demand(strlen($contents)<=VCF_UPLOAD_LIMIT,'VCF files must be 512 KiB or smaller.',413);

    // Parse the entire file before writing anything. portal() runs in a transaction.
    $cards=parseVcf($contents);
    global $eventCount;
    $importEventCount=$eventCount;
    try{
        foreach($cards as $card){
            // Each uploaded contact starts its own chain, like each due reminder.
            $eventCount=0;
            \post_message($ctx,$ctx['user_id'],$card['name'],$card['body'],[
                'vcard'=>['vcard',$card['properties']],
                'vcf'=>$card['vcf'],
                'user_id'=>null,
            ]);
        }
    }finally{
        $eventCount=$importEventCount;
    }
}

function parseVcf(string $contents): array {
    $contents=str_replace(["\r\n","\r"],"\n",$contents);
    if(str_starts_with($contents,"\xEF\xBB\xBF")){
        $contents=substr($contents,3);
    }
    \demand(mb_check_encoding($contents,'UTF-8') && !preg_match('/[\x00-\x08\x0B-\x1F\x7F]/',$contents),'Expected a UTF-8 vCard file.');
    $contents=preg_replace('/\n[ \t]/','',$contents);
    $cards=[];
    $card=null;
    foreach(explode("\n",$contents) as $line){
        if($line===''){
            continue;
        }
        if(strcasecmp($line,'BEGIN:VCARD')===0){
            \demand($card===null,'Nested vCards are invalid.');
            $card=['name'=>'','version'=>'','details'=>[],'properties'=>[],'lines'=>['BEGIN:VCARD']];
            continue;
        }
        \demand($card!==null,'Expected BEGIN:VCARD.');
        if(strcasecmp($line,'END:VCARD')===0){
            \demand(in_array($card['version'],['3.0','4.0'],true),'Only vCard 3.0 and 4.0 are supported.');
            $name=trim(str_replace(["\r","\n","\t"],' ',$card['name']));
            \demand($name!=='' && mb_strlen($name)<=200,'A vCard must have a full name of up to 200 characters.');
            \demand(count($cards)<VCF_CARD_LIMIT,'Import at most 100 contacts per file.');
            $card['lines'][]='END:VCARD';
            $cards[]=[
                'name'=>$name,
                'body'=>mb_substr(implode("\n",$card['details']),0,32000),
                'properties'=>$card['properties'],
                'vcf'=>encodeVcf($card['lines']),
            ];
            $card=null;
            continue;
        }
        \demand(preg_match('/^(?:[a-z0-9-]+\.)?([a-z0-9-]+)(?:;(?:"[^"]*"|[^:"])*)?:(.*)$/iD',$line,$parts),'Invalid vCard property.');
        $key=strtolower($parts[1]);
        \demand($key!=='begin' && $key!=='end','Invalid vCard boundary.');
        $card['lines'][]=$line;
        if(!in_array($key,['version','fn','tel','email','org','note'],true)){
            continue;
        }
        $value=preg_replace_callback('/\\\\([nN\\\\,;])/u',static function(array $m): string {
            return strtolower($m[1])==='n'?"\n":$m[1];
        },$parts[2]);
        if($key==='version'){
            \demand($card['version']==='','Duplicate vCard version.');
            $card['version']=$value;
        }elseif($key==='fn' && $card['name']===''){
            $card['name']=$value;
        }elseif($key!=='fn' && $value!==''){
            $card['details'][]=strtoupper($key).'·'.$value;
        }
        $type=$key==='tel' && strncasecmp($value,'tel:',4)===0?'uri':'text';
        $card['properties'][]=[$key,new \stdClass(),$type,$value];
    }
    \demand($card===null && $cards,'Expected one or more complete vCards.');
    return $cards;
}

function exportVcf(array $message): string {
    $data=json_decode($message['app_data'],true);
    if(is_string($data['vcf']??null) && $data['vcf']!==''){
        return $data['vcf'];
    }

    $lines=['BEGIN:VCARD','VERSION:3.0','FN:'.escapeVcfText($message['title']),'N:'.escapeVcfText($message['title']).';;;;'];
    foreach($data['vcard'][1]??[] as $property){
        $key=strtolower($property[0]??'');
        $value=$property[3]??null;
        if(!in_array($key,['tel','email','org','note'],true) || !is_string($value)){
            continue;
        }
        if($key==='tel' && strncasecmp($value,'tel:',4)===0){
            $value=substr($value,4);
        }
        $lines[]=strtoupper($key).':'.escapeVcfText($value);
    }
    $lines[]='END:VCARD';
    return encodeVcf($lines);
}

function escapeVcfText(string $text): string {
    return strtr($text,["\\"=>"\\\\","\r\n"=>"\\n","\r"=>"\\n","\n"=>"\\n",','=>'\\,',';'=>'\\;']);
}

function encodeVcf(array $lines): string {
    $result='';
    foreach($lines as $line){
        while(strlen($line)>75){
            $part=mb_strcut($line,0,75,'UTF-8');
            $result.=$part."\r\n";
            $line=' '.substr($line,strlen($part));
        }
        $result.=$line."\r\n";
    }
    return $result;
}

