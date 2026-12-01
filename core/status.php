<?php
function poll_status(string $privateDir, int $userId): void {
    $due=(int)@file_get_contents("$privateDir/$userId.event");
    $revision=@file_get_contents("$privateDir/$userId.rev");
    $since=field('revision',64,false);
    $changed=$since!=='' ? $since!==$revision : (int)@file_get_contents("$privateDir/$userId.flag")>0;
    if(is_file("$privateDir/dirty") || $revision===false || $changed || ($due && $due<=time())){
        header('Content-Type: application/json; charset=UTF-8');
        echo '{"sync":true}';
    }
    else http_response_code(204);
}
