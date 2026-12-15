<?php
namespace apps\sms;
require_once __DIR__.'/../core/header.php';

// Older firmware stored only the sender in the title. Use that same source for
// grouping and opening a conversation, including messages already in the room.
function conversations(): string {
    $raw="TRIM(CASE WHEN BINARY LEFT(title,4)='SMS ' THEN SUBSTRING(title,5) ELSE title END)";
    $digits="REPLACE(REPLACE(REPLACE(REPLACE(REPLACE(raw,' ',''),'(',''),')',''),'-',''),'.','')";
    return "SELECT id, last_changed_at, CASE WHEN digits REGEXP '^[+]?[0-9]{1,32}$'
        THEN CASE WHEN LEFT(digits,2)='00' THEN CONCAT('+',SUBSTRING(digits,3)) ELSE digits END
        ELSE raw END AS sender FROM (SELECT id,last_changed_at,raw,$digits AS digits
        FROM (SELECT id,last_changed_at,$raw AS raw FROM messages WHERE room_id=?) sms) formatted";
}
function renderRoomHeader($ctx){
    if(!\number('thread')){
        \p(\tr('Incoming SMS saved by your device.'));
    }
}
function renderRoomList($ctx){
    $room=$ctx['room_id'];
    $names=\contact_names($ctx['user_id']);
    $sql=conversations();
    if($thread=\number('thread')){ // messages
        $sender=\scalar("SELECT sender FROM ($sql) s WHERE id=?",[$room,$thread]);
        \demand($sender!==false,'SMS conversation unavailable.',404);
        \p(\b($names[$sender]??$sender));
        
        \page_rows("SELECT m.id,m.text,m.last_changed_at FROM ($sql) s JOIN messages m ON m.id=s.id
            WHERE BINARY s.sender=? ORDER BY m.last_changed_at DESC,m.id DESC",[$room,$sender],function($m)use($room){
            \nav(\compact_local_date($m['last_changed_at']).' '.\local_time($m['last_changed_at'], 'H:i').'·'.mb_substr($m['text'],0,64),
                ['op'=>'read','room_id'=>$room,'message_id'=>$m['id']]);
        },['thread'=>$thread]);
        \room_link(\tr('🔙SMS'),$room);
        return;
    }
    // conversations overview
    \page_rows("SELECT MIN(sender) AS sender,MAX(id) AS id,COUNT(*) AS total FROM ($sql) s
        GROUP BY BINARY sender ORDER BY MAX(last_changed_at) DESC,MAX(id) DESC",[$room],function($group)use($room,$names){
        \nav(($names[$group['sender']]??$group['sender']).' ('.$group['total'].')',
            ['op'=>'open','room_id'=>$room,'thread'=>$group['id']]);
    });
}
function messageTitle($ctx,$m){
    $sender=\sms_sender($m);
    return \contact_names($ctx['user_id'])[$sender]??$sender;
}
function renderMessage($ctx,$m){
    \p($m['text']);
    $phone=\dial_number(\sms_sender($m));
    if($phone===''){
        return;
    }

    \node('action',\href('sms:'.$phone,\tr('Reply')));
    
    if(!isset(\contact_names($ctx['user_id'])[$phone])){
        \nav(\tr('Add new contact'),['op'=>'open','room_id'=>\room_for($ctx['user_id'],'contacts'),'contact_sms'=>$m['id']]);
    }
}
