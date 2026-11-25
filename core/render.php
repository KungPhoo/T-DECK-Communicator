<?php
function node(string $type, mixed $value): void { $GLOBALS['nodes'][] = [$type,$value]; }
function group($title){node('group',tr($title));}
function p($text){node('p',$text);}
function hr(){node('hr','');}
function br(){node('br','');}
function li($text){node('li',$text);}
function pre($text){node('pre',$text);}
function table($rows){node('table',$rows);}
function b($text){return ['bold'=>(string)$text];}
function href($url,$displayText){
    if(is_string($url)){
        $query=parse_url($url,PHP_URL_QUERY);
        parse_str($query??$url,$route);
        $url=$route+['op'=>'open'];
    }
    return ['route'=>$url,'label'=>$displayText];
}
function nav($label,array $params){li(href($params,$label));}
function control($type,$name,$label,$default=''){node('input',compact('type','name','label','default'));}
function line_input($name,$label,$default=''){control('text',$name,tr($label),$default);}
function text_input($name,$label,$default=''){control('textarea',$name,tr($label),$default);}
function number_input($name,$label,$default=''){control('number',$name,tr($label),$default);}
function bool_input($name,$label,$default=''){control('checkbox',$name,tr($label),$default);}
function date_input($name,$label,$default=''){control('date',$name,tr($label),$default);}
function time_input($name,$label,$default=''){control('time',$name,tr($label),$default);}
function hidden_input($name,$value){control('hidden',$name,'',$value);}
function action($name,$label){node('action',href(['op'=>$name],tr($label)));}
function esc($s){return htmlspecialchars((string)$s,ENT_QUOTES|ENT_SUBSTITUTE,'UTF-8');}
function inline_html($s): string {
    if (!is_array($s)) return nl2br(esc($s));
    if (isset($s['bold'])) return '<strong>'.esc($s['bold']).'</strong>';
    return '<button name="route" value="'.esc(http_build_query($s['route'])).'">'.esc($s['label']).'</button>';
}
function render_html(array $nodes): void {
    header('Content-Type: text/html; charset=UTF-8');
    echo '<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Communicator</title><style>
    *{box-sizing:border-box}body{margin:0 auto;padding:1rem;max-width:46rem;background:#f5f4ec;color:#172b26;font:16px/1.45 monospace}h1{font-size:1.4rem;border-bottom:3px solid;padding-bottom:.4rem}h2{font-size:1.12rem;color:#215448}button,input,textarea{font:inherit;max-width:100%}button{background:#fffdf7;color:#164c40;border:1px solid #677e72;border-radius:3px;padding:.3rem .55rem;margin:.15rem 0;cursor:pointer}label{display:block;margin:.45rem 0}input,textarea{display:block;padding:.3rem}textarea{width:100%}ul{padding-left:1.3rem}td{padding:.1rem .25rem}pre{overflow:auto}p{overflow-wrap:anywhere}</style><h1>Communicator</h1><form method="post" action="index.php">';
    $list=false;
    foreach ($nodes as [$type,$v]) {
        if ($list && $type!=='li') {echo '</ul>'; $list=false;}
        switch ($type) {
        case 'group': echo '<h2>'.esc($v).'</h2>';break;
        case 'li': if (!$list) {echo '<ul>'; $list=true;} echo '<li>'.inline_html($v).'</li>';break;
        case 'p': echo '<p>'.inline_html($v).'</p>';break;
        case 'action': echo inline_html($v).' ';break;
        case 'pre': echo '<pre>'.esc($v).'</pre>';break;
        case 'hr': case 'br': echo "<$type>";break;
        case 'table': echo '<table>';foreach($v as $row){echo '<tr>';foreach($row as $cell) echo '<td>'.inline_html($cell).'</td>';echo '</tr>';}echo '</table>';break;
        case 'input':
            $n=esc($v['name']); $d=esc($v['default']); $t=$v['type'];
            if ($t!=='hidden') echo '<label>'.esc($v['label']);
            if ($t==='textarea') echo "<textarea name='$n'>$d</textarea>";
            elseif ($t==='checkbox') echo "<input type='checkbox' name='$n' value='1'".($v['default']?' checked':'').'>';
            else echo "<input type='$t' name='$n' value='$d'>";
            if ($t!=='hidden') echo '</label>';
        }
    }
    if($list) echo '</ul>';
    echo '</form></html>';
}
function render_native(array $nodes,int $width,int $height): void {
    $lines=[]; $controls=[]; $hidden=[];
    $wrap=function(string $s) use (&$lines,$width) {
        foreach(explode("\n",$s) as $part) {
            $line=''; $cells=0;
            foreach(mb_str_split($part) as $char){
                $w=mb_strwidth($char);
                if($cells+$w>$width){$lines[]=$line;$line='';$cells=0;}
                $line.=$char;$cells+=$w;
            }
            $lines[]=$line;
        }
    };
    foreach($nodes as [$type,$v]){
        if($type==='input' && $v['type']==='hidden'){$hidden[$v['name']]=$v['default'];continue;}
        if($type==='table'){foreach($v as $row)$wrap(implode(' ',$row));continue;}
        if($type==='input' || (is_array($v) && isset($v['route']))){
            $idx=count($controls)+1;
            $controls[]=['row'=>count($lines),'id'=>$idx]+$v;
            $wrap("[$idx] ".$v['label'].($type==='input'?' '.$v['default']:''));
        } else $wrap(match($type){'hr'=>str_repeat('-',$width),'group'=>'# '.$v,default=>is_array($v)?$v['bold']:$v});
    }
    header('Content-Type: application/json; charset=UTF-8');
    echo json_encode(compact('width','height','lines','controls','hidden')+['version'=>1],JSON_UNESCAPED_UNICODE|JSON_THROW_ON_ERROR);
}
