<?php
namespace apps\settings;
function admin($ctx): bool{return \scalar('SELECT role FROM users WHERE id=?',[$ctx['user_id']])==='admin';}
function renderRoomHeader($ctx){
    if(\number('accounts') || \number('account')){
        \demand(admin($ctx),'Administrator access required.',403);
        if($id=\number('account')){
            $name=\scalar("SELECT username FROM users WHERE id=? AND type='user'",[$id]);
            \demand($name!==false,'User unavailable.',404);
            \group($name);
            \control('password','replacement_password',\tr('New password'));
            \nav(\tr('Change password'),['op'=>'app.password','account'=>$id]);
        }else{
            \group('Manage users');
            \page_rows("SELECT id,username FROM users WHERE type='user' ORDER BY username,id",[],function($user)use($ctx){
                \nav($user['username'],['op'=>'open','room_id'=>$ctx['room_id'],'account'=>$user['id']]);
            },['accounts'=>1]);
        }
        \room_link(\tr('Settings'),$ctx['room_id']);
        return;
    }
    \line_input('timezone','Time zone',\zone()->getName());\action('app.zone','Save time zone');
    if($ctx['format']==='html'){
        \select_input('theme','Appearance',['leather'=>'Leather','retro'=>'Retro','neon'=>'Neon','office'=>'Office','floral'=>'Floral'],\setting($ctx['user_id'],'theme','office'));
        \action('app.theme','Save theme');
    }
    if(!admin($ctx))return;
    \group('System limits');
    foreach(['monthly'=>['Messages per sender per month','10000'],'page_size'=>['Messages per page','20'],'cascade'=>['Maximum cascading events','32']] as $key=>[$label,$default])
        \number_input($key,$label,\setting(\system_id(),$key,$default));
    \action('app.limits','Save limits');
    \group('Create account');\line_input('new_user','Username');\control('password','new_password',\tr('Initial password'));
    \bool_input('admin','Administrator');\line_input('email','Welcome email address (optional)');\bool_input('email_password','Include initial password in welcome email');\action('app.user','Create user');
    \nav(\tr('Manage users'),['op'=>'open','room_id'=>$ctx['room_id'],'accounts'=>1]);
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
    if($e['trigger']==='app.theme'){
        $theme=\field('theme',16);
        \demand(in_array($theme,['leather','retro','neon','office','floral'],true),'Unknown theme.');
        \set_setting($ctx['user_id'],'theme',$theme);return;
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
        $password=\password_field('new_password');
        $include=($_POST['email_password']??'')==='1';
        \demand(!$include || $email!=='','Enter a welcome email address.');
        \create_user($name,$password,($_POST['admin']??'')==='1'?'admin':'user');\housekeeping();
        if($email){
            $GLOBALS['welcome']=[$email,$name,$include?$password:null];
        }
        break;
    case 'app.password':
        $id=\number('account');
        \demand(\scalar("SELECT id FROM users WHERE id=? AND type='user'",[$id]),'User unavailable.',404);
        $hash=\account_password_hash(\password_field('replacement_password'));
        \query("UPDATE users SET password_hash=? WHERE id=? AND type='user'",[$hash,$id]);
        foreach(glob($GLOBALS['privateDir'].'/session-*') as $path){
            $session=json_decode(file_get_contents($path),true);
            if(($session['id']??null)===$id && !unlink($path)){
                throw new \RuntimeException('Session revocation failed.');
            }
        }
        \p(\tr('Password changed.'));
        break;
    case 'app.housekeeping':\housekeeping();break;
    default:\demand(false,'Unknown settings action.');
    }
}

