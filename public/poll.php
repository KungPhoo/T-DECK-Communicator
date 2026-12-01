<?php
declare(strict_types=1);
require_once __DIR__.'/../core/header.php';
require_once __DIR__.'/../core/status.php';

umask(0077);
header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');
$privateDir=getenv('COMMUNICATOR_PRIVATE')?:dirname(__DIR__).'/private';
try {
    demand(isset($_SERVER['HTTPS']) && !in_array(strtolower((string)$_SERVER['HTTPS']),['','off','0'],true),'HTTPS is required.',403);
    if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
        header('Allow: POST');
        throw new RequestError('POST required.',405);
    }
    $userId=number('user_id');
    demand($userId>0,'Expected a positive user_id.');
    $lock=fopen("$privateDir/request.lock",'c');
    if (!$lock || !flock($lock,LOCK_SH)) throw new RuntimeException('Lock unavailable.');
    demand(is_file("$privateDir/config.php"),'Installation required.',503);
    poll_status($privateDir,$userId);
} catch (Throwable $e) {
    $known=$e instanceof RequestError;
    http_response_code($known?$e->getCode():500);
    if (!$known) error_log('Communicator poll: '.get_class($e).' at '.basename($e->getFile()).':'.$e->getLine());
    header('Content-Type: application/json; charset=UTF-8');
    echo json_encode(['lines'=>[$known?$e->getMessage():'Polling unavailable.']],JSON_THROW_ON_ERROR);
}
