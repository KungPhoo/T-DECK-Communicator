<?php
namespace apps\favorites;
function renderRoomHeader($ctx){}
function renderRoomList($ctx){
    \page_rows("SELECT f.*,COALESCE(m.title,r.name) AS label FROM favorites f LEFT JOIN messages m ON f.target_type='message' AND m.id=f.target_id LEFT JOIN rooms r ON f.target_type='room' AND r.id=f.target_id JOIN room_members rm ON rm.room_id=COALESCE(m.room_id,r.id) AND rm.user_id=f.user_id WHERE f.user_id=? ORDER BY f.last_changed_at DESC,f.target_type,f.target_id",[$ctx['user_id']],function($f){
        if($f['target_type']==='room')\room_link($f['label'],$f['target_id']);
        else \message_link(['id'=>$f['target_id'],'title'=>$f['label']]);
    });
}
