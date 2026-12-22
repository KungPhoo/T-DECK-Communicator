<?php
require __DIR__.'/../core/images.php';
require __DIR__.'/../core/render.php';
function check($ok){if(!$ok)throw new RuntimeException('Image check failed');}
function tr($s){return $s;}

$guid=image_guid();
$data=['guid'=>$guid,'ascii'=>implode("\n",array_fill(0,15,str_repeat('@',15)))];
check(image_message_data(['app_data'=>json_encode(['image'=>$data])])===$data);
check(image_message_data(['app_data'=>'{"image":{"guid":"../../config.php","ascii":"bad"}}'])===null);
check(image_guid()!==$guid);
check(image_message_data(['app_data'=>'{}'])===null);
ob_start();
render_native([['image',['id'=>1,'title'=>'Test','ascii'=>$data['ascii']]]],30,40);
$rendered=ob_get_clean();
check(substr_count($rendered,"T\t".str_repeat('@',15)."\x1D")===15);

if(!extension_loaded('gd')){
    echo "Image metadata and native rendering checks passed; GD conversion skipped.\n";
    exit;
}
$path=tempnam(sys_get_temp_dir(),'communicator-image');
try{
    foreach([[40,10],[10,40],[15,15]] as [$w,$h]){
        $image=imagecreatetruecolor($w,$h);
        imagefilledrectangle($image,0,0,(int)($w/2),$h-1,0xffffff);
        imagepng($image,$path);
        $rows=explode("\n",image_ascii($path));
        check(count($rows)===15);
        foreach($rows as $row)check(strlen($row)===15);
        check(str_contains(implode('',$rows),'@'));
    }
}finally{unlink($path);}
echo "Image conversion and rendering checks passed.\n";
