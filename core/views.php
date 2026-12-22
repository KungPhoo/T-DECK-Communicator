<?php
function context(array $room,int $view): array {
    global $userId,$format;
    return ['room_id'=>(int)$room['id'],'view_room_id'=>$view,'user_id'=>$userId,'app'=>$room['app'],'format'=>$format];
}
function room_link(string $label,int $id): void {nav($label,['op'=>'open','room_id'=>$id]);}
function page_rows(string $sql,array $args,callable $render,array $keep=[]): void {
    global $page,$perPage,$ctx;
    $offset=$page*$perPage;
    $limit=$perPage+1;
    $rows=query("$sql LIMIT $limit OFFSET $offset",$args)->fetchAll();
    $route=['op'=>'open','room_id'=>$ctx['view_room_id']]+$keep;
    if($page) nav(tr('< Previous'),$route+['page'=>$page-1]);
    foreach(array_slice($rows,0,$perPage) as $row) $render($row);
    if(count($rows)>$perPage)nav(tr('More… >'),$route+['page'=>$page+1]);
}
function message_link(array $m): void {
    global $ctx;
    nav($m['title'],['op'=>'read','room_id'=>$ctx['view_room_id'],'message_id'=>$m['id']]);
}
function default_header(): void {
    line_input('title','Title');text_input('body','Message');action('send','Send');
}
function room_is_protected(string $app): bool {
    return $app!=='' && (apps()[$app]['persistent']??true);
}
function render_room(array $room): void {
    global $ctx;
    group($room['name']);
    $app=$room['app'];
    if(isset(apps()[$app]) && function_exists("apps\\$app\\renderRoomHeader")) hook($app,'renderRoomHeader',$ctx);
    else default_header();
    if(!isset(apps()[$app]) || !function_exists("apps\\$app\\renderRoomList")){
        page_rows('SELECT * FROM messages WHERE room_id=? ORDER BY last_changed_at DESC,id DESC',[$room['id']],function($m)use($app){
            global $ctx;
            if(isset(apps()[$app]) && function_exists("apps\\$app\\renderRoomMessage"))hook($app,'renderRoomMessage',$ctx,$m);
            else message_link($m);
        });
    }else hook($app,'renderRoomList',$ctx);
    if($ctx['format']==='html' && room_has_images((int)$room['id']))render_image_upload();
    if(isset(apps()[$app]) && function_exists("apps\\$app\\renderRoomFooter"))hook($app,'renderRoomFooter',$ctx);
    else {
        if(!(apps()[$app]['single_room']??false))action('invite_form','Invite a member');
        if($room['role']==='owner' && !room_is_protected($app))action('delete_room_form','Delete room');
    }
}
function can_delete(array $room,array $m): bool {
    global $userId;
    return (int)$m['sender_id']===$userId || $room['role']==='owner';
}
function message_edit_label(array $ctx,array $m): ?string {
    if(image_message_data($m))return null;
    if($m['sender_id']!=$ctx['user_id']){
        return null;
    }
    return $ctx['app']===''?'Edit':hook($ctx['app'],'editLabel',$ctx,$m);
}
function render_message(array $m,array $room): void {
    global $ctx;
    $app=$room['app'];
    group(hook($app,'messageTitle',$ctx,$m)??$m['title']);
    p($m['username'].'·'.local_time($m['last_changed_at']));
    if($image=image_message_data($m))node('image',['id'=>$m['id'],'title'=>$m['title'],'ascii'=>$image['ascii']]);
    elseif(isset(apps()[$app]) && function_exists("apps\\$app\\renderMessage"))hook($app,'renderMessage',$ctx,$m);
    else p($m['text']);
    if($app!=='' && !isset(apps()[$app]))p(tr('The original app is unavailable.'));
    if($m['event_at'])p(tr('Scheduled').'·'.local_time($m['event_at']));
    foreach(hook($app,'getMessageActions',$ctx,$m)??[] as $name=>$label)action($name,$label);
    \br();
    room_link('🔙'.$room['name'],$room['id']);
    if($label=message_edit_label($ctx,$m)){
        action('edit_form',$label);
    }
    if(can_delete($room,$m))action('delete_message_form','Delete');
    query('DELETE FROM unread_messages WHERE user_id=? AND message_id=?',[$ctx['user_id'],$m['id']]);
}
function portal(string $op): void {
    global $ctx,$userId,$perPage,$page,$username;
    $view=number('room_id')?:room_for($userId,'home');
    $room=room_access($view);
    $mid=number('message_id');
    $m=$mid?message_access($mid):null;
    $origin=$m?room_access($m['room_id']):$room;
    $ctx=context($origin,$view);
    $page=number('page',0,1000000);
    $perPage=(int)setting(system_id(),'page_size','20');
    $kind=$m?'message':'room';$target=$mid?:$view;
    switch($op){
    case 'notifications':
        group('Notifications');
        $items=synchronize($userId,$ctx['format']);
        if(!$items)p(tr('No unread messages.'));
        foreach($items as $item)message_link($item);
        break;
    case 'new_room':
        demand(!$m && $room['app']==='home','Use Home to create a room.');
        $peer=first('SELECT * FROM users WHERE username=? AND enabled=1',[field('peer',64)]);
        demand($peer && $peer['username']!=='@system','Unknown recipient.');
        $app=$peer['type']==='app'?substr($peer['username'],1):'';
        demand($app==='' || isset(apps()[$app]),'App unavailable.');
        $view=make_room($userId,field('name',160,false)?:$peer['username'],$app,$peer['id']);break;
    case 'invite':
        demand(!$m && !(apps()[$room['app']]['single_room']??false),'This room is private.');
        $peer=first('SELECT * FROM users WHERE username=? AND enabled=1',[field('peer',64)]);
        demand($peer && ($peer['type']==='user' || (apps()[substr($peer['username'],1)]['join']??false)),'User cannot join.');
        query('INSERT INTO room_members(room_id,user_id) VALUES(?,?) ON DUPLICATE KEY UPDATE room_id=VALUES(room_id)',[$view,$peer['id']]);break;
    case 'delete_room':
        demand(!$m && $room['role']==='owner' && !room_is_protected($room['app']),'Room deletion unavailable.',403);
        query("DELETE f FROM favorites f JOIN messages m ON f.target_id=m.id WHERE f.target_type='message' AND m.room_id=?",[$view]);
        query("DELETE FROM favorites WHERE target_type='room' AND target_id=?",[$view]);
        query('DELETE FROM rooms WHERE id=?',[$view]);
        $view=room_for($userId,'home'); break;
    case 'edit': case 'edit_form':
        demand($m && message_edit_label($ctx,$m),'Message editing unavailable.',403);
        if($op==='edit'){
            if($ctx['app']===''){
                query('UPDATE messages SET title=?,text=?,last_changed_at=UTC_TIMESTAMP(6) WHERE id=?',[field('title',200),field('body',32000,false),$mid]);
            }else{
                hook($ctx['app'],'editMessage',$ctx,$m);
            }
            query('UPDATE rooms SET changed_at=UTC_TIMESTAMP(6) WHERE id=?',[$origin['id']]);
            $m=message_access($mid);
        }
        break;
    case 'delete_message':
        demand($m && can_delete($origin,$m),'Message deletion unavailable.',403);
        query("DELETE FROM favorites WHERE target_type='message' AND target_id=?",[$mid]);
        query('DELETE FROM messages WHERE id=?',[$mid]);$m=null;$mid=0;break;
    case 'sms_import':
        demand(!$mid && $room['app']==='sms' && $room['role']==='owner'
            && $view===room_for($userId,'sms'),'Open your negotiated SMS room.',403);
        $receipt=field('sms_receipt',32);
        demand((bool)preg_match('/^[a-f0-9]{32}$/D',$receipt),'Invalid SMS receipt.');
        $key='sms_'.$receipt;
        if(setting($userId,$key,'')===''){
            post_message($ctx,$userId,field('title',200),field('body',32000,false));
            set_setting($userId,$key,(string)$view);
        }
        // A retry can also acknowledge an import committed by the previous firmware.
        hidden_input('sms_ack',$receipt);
        break;
    case 'image_upload':
        demand(!$m && $ctx['format']==='html' && room_has_images($view),'Invite @images first.',403);
        upload_image($ctx);
        break;
    case 'send':
        demand(!$m && (!isset(apps()[$room['app']]) || !function_exists('apps\\'.$room['app'].'\\renderRoomHeader')),'Use the room controls.');
        $receipt=field('sms_receipt',32,false);
        if($receipt===''){
            post_message($ctx,$userId,field('title',200),field('body',32000,false));
            break;
        }
        demand((bool)preg_match('/^[a-f0-9]{32}$/D',$receipt),'Invalid SMS receipt.');
        $key='sms_'.$receipt;
        $recorded=setting($userId,$key,'');
        demand($recorded==='' || $recorded===(string)$view,'SMS receipt belongs to a different room.',409);
        if($recorded===''){
            post_message($ctx,$userId,field('title',200),field('body',32000,false));
            set_setting($userId,$key,(string)$view);
        }
        hidden_input('sms_ack',$receipt);
        break;
    case 'star':
        if(scalar('SELECT 1 FROM favorites WHERE user_id=? AND target_type=? AND target_id=?',[$userId,$kind,$target]))
            query('DELETE FROM favorites WHERE user_id=? AND target_type=? AND target_id=?',[$userId,$kind,$target]);
        else query('INSERT INTO favorites(user_id,target_type,target_id) VALUES(?,?,?)',[$userId,$kind,$target]);
        break;
    case 'open': $m=null;$mid=0;break;
    case 'read': case 'delete_message_form': demand($m,'Choose a message.');break;
    case 'delete_room_form': case 'invite_form': demand(!$m,'Choose a room.');break;
    default:
        demand(str_starts_with($op,'app.') && isset(apps()[$ctx['app']]),'Unknown action.');
        if($m)demand(array_key_exists($op,hook($ctx['app'],'getMessageActions',$ctx,$m)??[]),'Action unavailable.',403);
        emit_event($ctx,['type'=>'action','trigger'=>$op,'id'=>$mid,'message_id'=>$mid]);
        if($m){
            $m=message_access($mid);
        }
    }
    $room=room_access($view);$ctx=context($m?$origin:$room,$view);
    if(($_POST['native_layout']??'')==='grid1'){
        hidden_input('sms_receipts','1');
        $smsRoom=room_for($userId,'sms');
        if($smsRoom>0){
            hidden_input('device_sms_room',(string)$smsRoom);
        }
    }
    hidden_input('room_id',$view);
    if($mid)hidden_input('message_id',$mid);

    // =================================
    // web-statusbar
    global $native;
    if(!$native){
        room_link(tr('Home'),room_for($userId,'home'));
    }
    if($m){
        room_link('🔙',$view);
    }

    $starred=scalar('SELECT 1 FROM favorites WHERE user_id=? AND target_type=? AND target_id=?',[$userId,$mid?'message':'room',$mid?:$view]);
    action('star',$starred?'★':'☆'); // toggle starred/favorites
    action('notifications','🔔⋮☰');   // show notification list

    if(!$native){
        action('logout','🚪 Sign Out');
    }
    // =================================


    hr();

    if($op==='edit_form'){
        if($ctx['app']===''){
            group('Edit message');
            line_input('title','Title',$m['title']);
            text_input('body','Message',$m['text']);
        }else{
            hook($ctx['app'],'renderEditForm',$ctx,$m);
        }
        action('edit','Save changes');
        action('read','Cancel');
    }
    elseif($op==='invite_form'){group('Invite a member');user_input('peer','Username','invite');action('invite','Invite');}
    elseif($op==='delete_room_form' || $op==='delete_message_form'){group('Confirm deletion');action($mid?'delete_message':'delete_room','Confirm delete');}
    elseif($m)render_message($m,$origin);
    else render_room($room);
}

