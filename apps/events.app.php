<?php
namespace apps\events;
function renderRoomHeader($ctx){}
function renderRoomList($ctx){
    \page_rows('SELECT m.* FROM messages m JOIN room_members rm ON rm.room_id=m.room_id WHERE rm.user_id=? AND m.event_at IS NOT NULL ORDER BY m.event_done_at IS NULL DESC,m.event_at,m.id',[$ctx['user_id']],function($m){
        $m['title']=\local_time($m['event_at']).' · '.$m['title'].($m['event_done_at']?' ✓':'');\message_link($m);
    });
}
