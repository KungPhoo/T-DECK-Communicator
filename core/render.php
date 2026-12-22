<?php
function b($text){return ['bold'=>(string)$text];}
function href($url,$displayText){
    if(is_string($url) && preg_match('/^(?:tel|sms):\+?[0-9*#-]{1,32}$/D', $url)){
        return ['device_uri'=>$url,'label'=>$displayText];
    }
    if(is_string($url)){
        $query=parse_url($url,PHP_URL_QUERY);
        parse_str($query??$url,$route);
        $url=$route+['op'=>'open'];
    }
    return ['route'=>$url,'label'=>$displayText];
}

function li($text){node('li',$text);}

function node(string $type, mixed $value): void { $GLOBALS['nodes'][] = [$type,$value]; }
function group($title){node('group',tr($title));} // ends an open group, starts a new one
function p($text){node('p',$text);}
function hr(){node('hr','');}
function br(){node('br','');}
function pre($text){node('pre',$text);}
function table($rows){node('table',$rows);}
function control($type,$name,$label,$default=''){node('input',compact('type','name','label','default'));}
function line_input($name,$label,$default=''){
    $input=['type'=>'text','name'=>$name,'label'=>tr($label),'default'=>$default];
    node('input',$input);
}
function select_input($name,$label,array $options,$default=''){
    node('input',['type'=>'select','name'=>$name,'label'=>tr($label),'default'=>$default,'options'=>$options]);
}
function user_input(string $name,string $label,string $purpose): void {
    global $native,$userId;
    if($native){line_input($name,$label);return;}
    $options=[''=>tr($purpose==='contact'?'None':'Choose a user')];
    foreach(query("SELECT id,username,type FROM users WHERE enabled=1 AND username<>'@system' ORDER BY type,username") as $u){
        if($purpose==='contact' && $u['type']!=='user')continue;
        if($purpose==='invite' && $u['type']==='app' && !(apps()[substr($u['username'],1)]['join']??false))continue;
        if($purpose==='room' && $u['type']==='app' && !isset(apps()[substr($u['username'],1)]))continue;
        $options[$u['username']]=$u['username'];
    }
    select_input($name,$label,$options);
}
function text_input($name,$label,$default=''){control('textarea',$name,tr($label),$default);}
function number_input($name,$label,$default=''){control('number',$name,tr($label),$default);}
function bool_input($name,$label,$default=''){control('checkbox',$name,tr($label),$default);}
function date_input($name,$label,$default=''){control('date',$name,tr($label),$default);}
function time_input($name,$label,$default=''){control('time',$name,tr($label),$default);}
function hidden_input($name,$value){control('hidden',$name,'',$value);}
function action($name,$label){node('action',href(['op'=>$name],tr($label)));}
function esc($s){return htmlspecialchars((string)$s,ENT_QUOTES|ENT_SUBSTITUTE,'UTF-8');}
function nav($label,array $params){node('action',href($params,$label)); br();}

function inline_html($s): string {
    if (!is_array($s)) return nl2br(esc($s));
    if (isset($s['device_uri'])) return '<a href="'.esc($s['device_uri']).'">'.esc($s['label']).'</a>';
    if (isset($s['bold'])) return '<strong>'.esc($s['bold']).'</strong>';
    return '<button name="route" value="'.esc(http_build_query($s['route'])).'">'.esc($s['label']).'</button>';
}
function render_html(array $nodes): void {
    header('Content-Type: text/html; charset=UTF-8');
    $encoding='';
    foreach($nodes as [$type,$value]){
        if($type==='input' && $value['type']==='file'){
            $encoding=' enctype="multipart/form-data"';
            break;
        }
    }
    global $userId,$session;
    $signedIn=isset($userId,$session) && $session['mode']==='browser' && (bool)array_filter($nodes,static fn($n)=>$n[0]==='input' && $n[1]['name']==='session');
    $theme=$signedIn?setting($userId,'theme','office'):'office';
    if(!in_array($theme,['leather','retro','neon','office','floral'],true))$theme='office';
    echo '<!doctype html><html lang="en" data-theme="'.esc($theme).'"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Communicator</title><link rel="manifest" href="manifest.webmanifest"><link rel="icon" href="icon.svg" type="image/svg+xml"><link rel="stylesheet" href="style.css"><script src="pwa.js" defer></script></head><body><header class="masthead"><h1>Communicator</h1>';
    if($signedIn)echo '<div class="pwa-tools" data-user="'.(int)$userId.'"><span id="unread" aria-live="polite"></span><button type="button" id="enable-notifications" hidden>Enable notifications</button></div>';
    echo '</header><main><form method="post" action="index.php"'.$encoding.'>';
    $list=false;
    $group=false;
    foreach ($nodes as [$type,$v]) {
        if ($list && $type!=='li') {echo '</ul>'; $list=false;}
        switch ($type) {
        case 'group': {
            if($list) {echo '</ul>';}
            $list=false;
            if($group){echo '</div>';}
            $group=true;
            echo '<div class="group">';
            echo '<h2>'.esc($v).'</h2>';
            break;
        }
        case 'li': if (!$list) {echo '<ul>'; $list=true;} echo '<li>'.inline_html($v).'</li>';break;
        case 'p': echo '<p>'.inline_html($v).'</p>';break;
        case 'action': echo inline_html($v).' ';break;
        case 'image': echo '<figure><img class="message-image" src="index.php?image='.(int)$v['id'].'" alt="'.esc($v['title']).'" loading="lazy"></figure>';break;
        case 'pre': echo '<pre>'.esc($v).'</pre>';break;
        case 'hr': case 'br': echo "<$type>";break;
        case 'table': echo '<table>';foreach($v as $row){echo '<tr>';foreach($row as $cell) echo '<td>'.inline_html($cell).'</td>';echo '</tr>';}echo '</table>';break;
        case 'input':
            $n=esc($v['name']); $d=esc($v['default']); $t=$v['type'];
            if ($t!=='hidden') echo '<label>'.esc($v['label']);
            if ($t==='select') {
                echo "<select name='$n'>";
                foreach($v['options'] as $value=>$label)echo '<option value="'.esc($value).'"'.((string)$value===(string)$v['default']?' selected':'').'>'.esc($label).'</option>';
                echo '</select>';
            }
            elseif ($t==='textarea') echo "<textarea name='$n'>$d</textarea>";
            elseif ($t==='checkbox') echo "<input type='checkbox' name='$n' value='1'".($v['default']?' checked':'').'>';
            elseif ($t==='file') echo "<input type='file' name='$n' accept='$d'>";
            else echo "<input type='$t' name='$n' value='$d'>";
            if ($t!=='hidden') echo '</label>';
        }
    }
    if($list) echo '</ul>';
    if($group){echo '</div>';}
    echo '</form></main></body></html>';
}
function local_substitution(string $type, string $identifier): void {
    node('substitution', [$type, $identifier]);
}

function native_command(string $id, string ...$fields): void {
    foreach ($fields as $field) {
        $id .= "\t".str_replace(["\t", "\x1D"], ' ', $field);
    }
    echo $id, "\x1D";
}


function nativeBold($str){
    $bstr='░';
    foreach (mb_str_split($str) as $char) {
        if($char == ' ') {$char = '░';}
        // TODO all upper case
        //$bstr=$bstr.$char.'░';
    }
    return $bstr;
}

function native_inline($value): void {
    if (is_array($value) && isset($value['device_uri'])) {
        native_command('a', $value['device_uri'], $value['label']);
    } elseif (is_array($value) && isset($value['route'])) {
        native_command('a', http_build_query($value['route']), $value['label']);
    } else {
        native_command('T', is_array($value) ? nativeBold($value['bold']) : (string)$value);
    }
}

function render_native(array $nodes, int $width, int $height): void {
    header('Content-Type: text/plain; charset=UTF-8');
    $inputs = ['text'=>'i', 'password'=>'i', 'number'=>'i', 'textarea'=>'I', 'checkbox'=>'b',
               'date'=>'d', 'time'=>'t'];
    $grid = ($_POST['native_layout'] ?? '') === 'grid1';
    $inActions = false;
    foreach ($nodes as [$type, $v]) {
        if ($grid && $type === 'action') {
            native_inline($v);
            $inActions = true;
            continue;
        }
        if ($inActions && !($type === 'input' && $v['type'] === 'hidden')) {
            if ($type !== 'br') {
                native_command('n');
            }
            $inActions = false;
        }
        if ($grid && $type === 'group') { native_command('g', (string)$v); continue; }
        if ($grid && $type === 'li') { native_command('>'); native_inline($v); native_command('n'); continue; }
        switch ($type) {
        case 'input':
            if ($v['type'] === 'file') {
                break;
            }
            if ($v['type'] === 'hidden') {
                native_command('h', $v['name'], $v['default']);
                break;
            }
            if (!isset($inputs[$v['type']])) {
                throw new UnexpectedValueException('Unsupported native input type');
            }
            $default = $v['type'] === 'checkbox' ? ($v['default'] ? '1' : '0') : $v['default'];
            native_command($inputs[$v['type']], $v['label'], $v['name'], (string)$default);
            native_command('n');
            break;
        case 'table':
            foreach ($v as $row) {
                if ($grid && $row && count($row) < 15 && !array_filter($row, 'is_array')) {
                    native_command('c', ...array_map('strval', array_values($row)));
                    continue;
                }
                $first = true;
                foreach ($row as $cell) {
                    if (!$first) native_command('T', ' ');
                    native_inline($cell);
                    $first = false;
                }
                native_command('n');
            }
            break;
        case 'image':
            foreach(explode("\n",$v['ascii']) as $row){native_command('T',$row);native_command('n');}
            break;
        case 'br': native_command('n'); break;
        case 'hr': native_command('-'); native_command('n'); break;
        case 'substitution': native_command('s', ...$v); break;
        default:
            native_inline($v);
            native_command('n');
        }
    }
}

