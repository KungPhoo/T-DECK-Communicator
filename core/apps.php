<?php
function apps(): array {
    static $catalog;
    if(isset($catalog)) return $catalog;
    $catalog=[];
    foreach(glob(__DIR__.'/../apps/*.app.php') as $path){
        $name=basename($path,'.app.php');
        demand(preg_match('/^[a-z][a-z0-9_]{0,47}$/D',$name) && $name!=='system','Invalid app name.');
        $meta=substr($path,0,-3).'json';
        if(!is_file($meta))continue;
        $cfg=json_decode(file_get_contents($meta),true);
        foreach(['required','single_room','join','persistent'] as $key) demand(is_bool($cfg[$key]??null),'Invalid app manifest.');
        demand(!($cfg['single_room'] && $cfg['join']),'Single-room apps cannot join rooms.');
        $catalog[$name]=$cfg;
        require_once $path;
    }
    return $catalog;
}
function hook(string $app,string $method,...$args){
    if(!isset(apps()[$app])) return null;
    $fn="apps\\$app\\$method";
    return function_exists($fn)?$fn(...$args):null;
}
function make_room(int $owner,string $name,string $app,int $peer): int {
    if($app!=='' && apps()[$app]['single_room'] && ($id=room_for($owner,$app))) return $id;
    query('INSERT INTO rooms(name,app) VALUES(?,?)',[$name,$app]);
    $id=(int)db()->lastInsertId();
    query("INSERT INTO room_members VALUES(?,?,'owner')",[$id,$owner]);
    if($peer!==$owner) query("INSERT INTO room_members VALUES(?,?,'member')",[$id,$peer]);
    return $id;
}
function housekeeping(): void {
    query("UPDATE users SET enabled=0 WHERE type='app' AND username<>'@system'");
    foreach(apps() as $name=>$cfg){
        query("INSERT INTO users(username,type) VALUES(?,'app') ON DUPLICATE KEY UPDATE enabled=1",['@'.$name]);
        $peer=(int)scalar('SELECT id FROM users WHERE username=?',['@'.$name]);
        if($cfg['required'])foreach(query("SELECT id FROM users WHERE type='user' AND enabled=1") as $u){
            if(!room_for($u['id'],$name))make_room($u['id'],ucfirst($name),$name,$peer);
        }
    }
}
function emit_event(array $ctx,array $event): void {
    global $eventCount;
    demand(++$eventCount <= (int)setting(system_id(),'cascade','32'),'Event cascade limit exceeded.',409);
    hook($ctx['app'],'handleEvent',$ctx,$event);
}
function post_message(array $ctx,int $sender,string $title,string $body,array $data=[],?string $due=null): int {
    demand($title!=='' && mb_strlen($title)<=200 && mb_strlen($body)<=32000,'Message is too long or missing a title.');
    $quota=(int)setting(system_id(),'monthly','10000');
    $month=gmdate('Y-m-01');
    query('INSERT INTO message_usage VALUES(?,?,1) ON DUPLICATE KEY UPDATE sent=sent+1',[$sender,$month]);
    demand((int)scalar('SELECT sent FROM message_usage WHERE user_id=? AND month_start=?',[$sender,$month])<=$quota,'Monthly message limit reached.',409);
    if($ctx['app']!=='' && !isset(apps()[$ctx['app']])) $body.="\n".tr('The original app is unavailable.');
    query('INSERT INTO messages(room_id,sender_id,title,text,app_data,event_at) VALUES(?,?,?,?,?,?)',[$ctx['room_id'],$sender,$title,$body,json_encode($data,JSON_THROW_ON_ERROR),$due]);
    $id=(int)db()->lastInsertId();
    query("INSERT INTO unread_messages SELECT rm.user_id,? FROM room_members rm JOIN users u ON u.id=rm.user_id WHERE rm.room_id=? AND u.type='user'",[$id,$ctx['room_id']]);
    query('UPDATE rooms SET changed_at=UTC_TIMESTAMP(6) WHERE id=?',[$ctx['room_id']]);
    foreach(query("SELECT u.username FROM users u JOIN room_members rm ON rm.user_id=u.id WHERE rm.room_id=? AND u.type='app' AND u.enabled=1",[$ctx['room_id']]) as $u){
        $target=$ctx;$target['app']=substr($u['username'],1);
        emit_event($target,['type'=>'message','trigger'=>'received','id'=>$id,'message_id'=>$id]);
    }
    return $id;
}
function synchronize(int $user,string $format): array {
    $due=query('SELECT m.*,r.app FROM messages m JOIN rooms r ON r.id=m.room_id JOIN room_members rm ON rm.room_id=r.id WHERE rm.user_id=? AND m.event_done_at IS NULL AND m.event_at<=UTC_TIMESTAMP() ORDER BY m.event_at,m.id LIMIT 20 FOR UPDATE',[$user])->fetchAll();
    foreach($due as $m){
        $GLOBALS['eventCount']=0; // Each due message starts an independent chain.
        $ctx=['user_id'=>$user,'app'=>$m['app'],'room_id'=>$m['room_id'],'view_room_id'=>$m['room_id'],'format'=>$format];
        query('UPDATE messages SET event_done_at=UTC_TIMESTAMP() WHERE id=?',[$m['id']]);
        if(isset(apps()[$m['app']]) && function_exists('apps\\'.$m['app'].'\\handleEvent')) emit_event($ctx,['type'=>'scheduled','trigger'=>'due','id'=>$m['id'],'message_id'=>$m['id']]);
        else post_message($ctx,system_id(),tr('Scheduled message'),$m['title']);
    }
    return query('SELECT m.id,m.room_id,m.title FROM unread_messages u JOIN messages m ON m.id=u.message_id WHERE u.user_id=? AND m.sender_id<>u.user_id ORDER BY m.id DESC LIMIT 100',[$user])->fetchAll();
}
function reminder(array $ctx,array $event): void {
    $m=message_access($event['message_id']);
    $sender=(int)scalar('SELECT id FROM users WHERE username=?',['@'.$ctx['app']]);
    post_message($ctx,$sender,tr('Reminder').' · '.mb_substr($m['title'],0,185),$m['text']?:$m['title'],['source'=>$m['id']]);
}
