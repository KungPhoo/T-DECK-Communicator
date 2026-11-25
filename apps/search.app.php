<?php
namespace apps\search;
function renderRoomHeader($ctx){\line_input('term','Search messages',\field('term',200,false));\action('app.search','Search');}
function handleEvent($ctx,$event){if($event['type']==='action')\demand($event['trigger']==='app.search','Unknown search action.');}
function renderRoomList($ctx){
    $term=\field('term',200,false);
    if($term==='')return;
    \page_rows('SELECT m.* FROM messages m JOIN room_members rm ON rm.room_id=m.room_id WHERE rm.user_id=? AND (LOCATE(?,m.title)>0 OR LOCATE(?,m.text)>0) ORDER BY m.last_changed_at DESC,m.id DESC',[$ctx['user_id'],$term,$term],'message_link',['term'=>$term]);
}
