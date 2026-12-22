<?php
namespace apps\home;
function renderRoomHeader($ctx){
    // global $username;
    // \p(\b($username.' · '.local_time(gmdate('Y-m-d H:i:s'))));
}
function renderRoomFooter($ctx){
    \group("Add User");
    \user_input('peer','Username or @app','room');
    \line_input('name','Room name (optional)');
    \action('new_room','Open or create room');
}
function renderRoomList($ctx){
    $previous=null;//
    \page_rows("SELECT r.* FROM rooms r JOIN room_members rm ON rm.room_id=r.id JOIN (SELECT s.app,MAX(s.changed_at) AS latest FROM rooms s JOIN room_members sm ON sm.room_id=s.id WHERE sm.user_id=? GROUP BY s.app) g ON g.app=r.app WHERE rm.user_id=? ORDER BY (r.app='favorites') DESC,g.latest DESC,r.app,r.changed_at DESC,r.id DESC",[$ctx['user_id'],$ctx['user_id']],function($r)use(&$previous){
        if($r['app']!==$previous){\group($r['app']?'@'.$r['app']:'Conversations');$previous=$r['app'];}
        \room_link($r['name'],$r['id']);
    });
}

