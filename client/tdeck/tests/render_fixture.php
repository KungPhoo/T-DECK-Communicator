<?php
require __DIR__.'/../../../core/render.php';
function tr($s){return $s;}
$_POST['native_layout']='grid1';
group('Notes');hidden_input('room_id','17');li('One item');line_input('title','Title','Tea 🫖');
bool_input('seen','Seen',false);table([['A','B'],['1','2']]);action('send','Send');hidden_input('extra','1');action('open','Open');br();action('back','Back');
render_native($GLOBALS['nodes'],30,40);
