<?php
require_once __DIR__.'/vendor/php-image-to-ascii-art/image_to_ascii.php';

function room_has_images(int $roomId): bool {
    return (bool)scalar("SELECT 1 FROM room_members rm JOIN users u ON u.id=rm.user_id
        WHERE rm.room_id=? AND u.username='@images' AND u.enabled=1",[$roomId]);
}

function render_image_upload(): void {
    group('Share a picture');
    if(!extension_loaded('gd')){
        p(tr('Image uploads require the PHP GD extension.'));
        return;
    }
    line_input('image_title','Caption (optional)');
    control('file','picture','Picture','image/png,image/jpeg,image/gif,image/webp');
    action('image_upload','Upload picture');
}

function image_guid(): string {
    $b=random_bytes(16);
    $b[6]=chr((ord($b[6])&15)|64);
    $b[8]=chr((ord($b[8])&63)|128);
    return vsprintf('%s%s-%s-%s-%s-%s%s%s',str_split(bin2hex($b),4));
}

function image_ascii(string $path): string {
    // Upstream preserves aspect ratio within the requested dimensions.
    // Center its result in an exactly 15 x 15 character canvas.
    $lines=explode("\n",imageToAscii($path,15,15));
    $top=intdiv(15-count($lines),2);
    $result=array_fill(0,$top,str_repeat(' ',15));
    foreach($lines as $line)$result[]=str_pad($line,15,' ',STR_PAD_BOTH);
    return implode("\n",array_pad($result,15,str_repeat(' ',15)));
}

function upload_image(array $ctx): void {
    global $privateDir,$pendingImage;
    demand(extension_loaded('gd'),'Image uploads require PHP GD.',503);
    $file=$_FILES['picture']??[];
    demand(($file['error']??null)===UPLOAD_ERR_OK && is_uploaded_file($file['tmp_name']),'Choose a picture within the upload limit.');
    $source=$file['tmp_name'];
    demand(filesize($source)<=8*1024*1024,'Picture exceeds 8 MiB.',413);
    $info=@getimagesize($source);
    demand($info && in_array($info[2],[IMAGETYPE_JPEG,IMAGETYPE_PNG,IMAGETYPE_GIF,IMAGETYPE_WEBP],true),'Choose a JPEG, PNG, GIF or WebP picture.');
    demand($info[0]>0 && $info[1]>0 && $info[0]*$info[1]<=8000000,'Picture exceeds 8 megapixels.',413);
    $picture=@imagecreatefromstring(file_get_contents($source));
    demand($picture!==false,'Cannot decode this picture.');
    $dir="$privateDir/images";
    demand(is_dir($dir) || mkdir($dir,0700),'Cannot create image storage.',503);
    $guid=image_guid();
    $path="$dir/$guid";
    // Re-encode validated raster pixels to avoid serving arbitrary uploaded bytes.
    $pendingImage=$path;
    imagesavealpha($picture,true);
    demand(imagepng($picture,$path),'Cannot save picture.',503);
    unset($picture);
    $ascii=image_ascii($path);
    post_message($ctx,$ctx['user_id'],field('image_title',200,false)?:tr('Picture'),$ascii,
        ['image'=>['guid'=>$guid,'ascii'=>$ascii]]);
}

function image_message_data(array $message): ?array {
    $image=json_decode($message['app_data']??'{}',true)['image']??null;
    if(!is_array($image) || !is_string($image['guid']??null) || !is_string($image['ascii']??null))return null;
    return preg_match('/^[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}$/D',$image['guid'])?$image:null;
}

function serve_image(array $message): void {
    global $privateDir;
    $image=image_message_data($message);
    demand($image,'Image unavailable.',404);
    $path="$privateDir/images/".$image['guid'];
    demand(is_file($path) && is_readable($path),'Image unavailable.',404);
    header('Content-Type: image/png');
    header('Content-Length: '.filesize($path));
    header('Content-Disposition: inline');
    readfile($path);
}
