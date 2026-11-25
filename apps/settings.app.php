<?php
namespace apps\settings;
function admin($ctx): bool{return \scalar('SELECT role FROM users WHERE id=?',[$ctx['user_id']])==='admin';}
function renderRoomHeader($ctx){
    \line_input('timezone','Time zone',\zone()->getName());\action('app.zone','Save time zone');
    if(!admin($ctx))return;
    \group('System limits');
    foreach(['monthly'=>['Messages per sender per month','10000'],'page_size'=>['Messages per page','20'],'cascade'=>['Maximum cascading events','32']] as $key=>[$label,$default])
        \number_input($key,$label,\setting(\system_id(),$key,$default));
    \action('app.limits','Save limits');
    \group('Create account');\line_input('new_user','Username');\control('password','new_password',\tr('Initial password'));
    \bool_input('admin','Administrator');\line_input('email','Welcome email address (optional)');\action('app.user','Create user');
    \group('Installed apps');foreach(array_keys(\apps()) as $name)\li('@'.$name);
    \action('app.housekeeping','Run housekeeping');
}
function renderRoomList($ctx){}
function handleEvent($ctx,$e){
    if($e['type']!=='action')return;
    \demand(!$e['message_id'],'Invalid settings action.');
    if($e['trigger']==='app.zone'){
        $zone=\field('timezone',80);\demand(in_array($zone,\DateTimeZone::listIdentifiers(),true),'Unknown time zone.');
        \set_setting($ctx['user_id'],'timezone',$zone);return;
    }
    \demand(admin($ctx),'Administrator access required.',403);
    switch($e['trigger']){
    case 'app.limits':
        foreach(['monthly'=>1000000,'page_size'=>200,'cascade'=>1000] as $key=>$max){
            $n=\number($key,0,$max);\demand($n>0,'Limits must be positive.');\set_setting(\system_id(),$key,(string)$n);
        }break;
    case 'app.user':
        $name=\field('new_user',64);$email=\field('email',254,false);
        \demand(!$email || filter_var($email,FILTER_VALIDATE_EMAIL),'Invalid email address.');
        \create_user($name,\password_field('new_password'),\number('admin',0,1)?'admin':'user');\housekeeping();
        if($email)$GLOBALS['welcome']=[$email,$name];
        break;
    case 'app.housekeeping':\housekeeping();break;
    default:\demand(false,'Unknown settings action.');
    }
}
