<?php
function tr(string $text): string { return $text; }

class RequestError extends RuntimeException {}
function demand($ok, string $message, int $code = 400): void {
    if (!$ok) throw new RequestError(tr($message), $code);
}
function field(string $key, int $limit = 160, bool $required = true): string {
    $value = $_POST[$key] ?? '';
    demand(is_string($value) && mb_check_encoding($value, 'UTF-8'), 'Invalid input.');
    $value = trim($value);
    demand((!$required || $value !== '') && mb_strlen($value) <= $limit, "Invalid field: $key");
    return $value;
}
function number(string $key, int $default = 0, int $max = 2147483647): int {
    $value = $_POST[$key] ?? (string)$default;
    demand(is_string($value) && ctype_digit($value) && (float)$value <= $max, "Invalid number: $key");
    return (int)$value;
}
function db(): PDO {
    global $config;
    static $db;
    if (!$db) {
        $db = connection($config);
        $db->exec("SET time_zone = '+00:00'");
    }
    return $db;
}
function connection(array $c): PDO {
    return new PDO($c['dsn'], $c['db_user'], $c['db_pass'], [
        PDO::ATTR_ERRMODE=>PDO::ERRMODE_EXCEPTION, PDO::ATTR_DEFAULT_FETCH_MODE=>PDO::FETCH_ASSOC,
        PDO::ATTR_EMULATE_PREPARES=>false
    ]);
}
function query(string $sql, array $args=[]): PDOStatement {
    $s = db()->prepare($sql);
    $s->execute($args);
    return $s;
}
function first(string $sql, array $args=[]) { return query($sql,$args)->fetch(); }
function scalar(string $sql, array $args=[]) { return query($sql,$args)->fetchColumn(); }
function system_id(): int { return (int)scalar("SELECT id FROM users WHERE username='@system'"); }
function setting(int $user,string $name,string $default): string {
    $value = scalar('SELECT value FROM settings WHERE user_id=? AND name=?',[$user,$name]);
    return $value === false ? $default : $value;
}
function set_setting(int $user,string $name,string $value): void {
    query('INSERT INTO settings VALUES(?,?,?) ON DUPLICATE KEY UPDATE value=VALUES(value)',[$user,$name,$value]);
}
function zone(): DateTimeZone {
    global $userId;
    return new DateTimeZone(setting($userId,'timezone','UTC'));
}
function local_time(string $utc,string $format='Y-m-d H:i'): string {
    return (new DateTimeImmutable($utc,new DateTimeZone('UTC')))->setTimezone(zone())->format($format);
}
function compact_local_date(string $utc): string
{
    $timezone = zone();
    $date = (new DateTimeImmutable($utc, new DateTimeZone('UTC')))
        ->setTimezone($timezone);
    $today = new DateTimeImmutable('now', $timezone);

    if ($date->format('Y-m-d') === $today->format('Y-m-d')) {
        return tr('Today');
    }
    if ($date->format('o-W') === $today->format('o-W')) {
        return $date->format('D'); // Mon
    }
    if ($date->format('Y') === $today->format('Y')) {
        return $date->format('j M'); // 14 Nov
    }
    return $date->format('Y-m-d'); // 2025-11-14
}
function room_for(int $user,string $app): int {
    return (int)scalar('SELECT r.id FROM rooms r JOIN room_members rm ON rm.room_id=r.id WHERE rm.user_id=? AND r.app=? ORDER BY r.id LIMIT 1',[$user,$app]);
}
function room_access(int $id): array {
    global $userId;
    $room = first('SELECT r.*,rm.role FROM rooms r JOIN room_members rm ON rm.room_id=r.id WHERE r.id=? AND rm.user_id=?',[$id,$userId]);
    demand($room,'Room unavailable.',404);
    return $room;
}
function message_access(int $id): array {
    global $userId;
    $m = first('SELECT m.*,u.username FROM messages m JOIN users u ON u.id=m.sender_id JOIN room_members rm ON rm.room_id=m.room_id WHERE m.id=? AND rm.user_id=?',[$id,$userId]);
    demand($m,'Message unavailable.',404);
    return $m;
}
function write_private(string $name,string $value): void {
    global $privateDir;
    $path="$privateDir/$name";
    if(is_file($path) && file_get_contents($path)===$value)return;
    $tmp = tempnam($privateDir,'tmp');
    if (!$tmp || file_put_contents($tmp,$value) !== strlen($value) || !rename($tmp,"$privateDir/$name")) {
        throw new RuntimeException('Private directory write failed.');
    }
}
function rebuild_cache(): void {
    global $privateDir;
    foreach (query("SELECT id FROM users WHERE type='user'") as $u) {
        $id = $u['id'];
        $next = scalar('SELECT UNIX_TIMESTAMP(MIN(m.event_at)) FROM messages m JOIN room_members rm ON rm.room_id=m.room_id WHERE rm.user_id=? AND m.event_done_at IS NULL',[$id]);
        write_private("$id.event",(string)(int)$next);
        $unread = 0;
        $hash=hash_init('sha256');
        foreach(query('SELECT u.message_id FROM unread_messages u JOIN messages m ON m.id=u.message_id WHERE u.user_id=? AND m.sender_id<>u.user_id ORDER BY u.message_id',[$id]) as $r){
            $unread++;
            hash_update($hash,$r['message_id'].',');
        }
        write_private("$id.flag",(string)$unread);
        hash_update($hash,'@'.(int)$next);
        write_private("$id.rev",hash_final($hash));
    }
    if (is_file("$privateDir/dirty") && !unlink("$privateDir/dirty")) throw new RuntimeException('Cache update failed.');
}
function account_password_hash(string $password): string {
    demand(strlen($password)>=12 && strlen($password)<=72,'Use a password of 12–72 bytes.');
    return password_hash($password,PASSWORD_DEFAULT);
}
function create_user(string $name,string $password,string $role): int {
    demand(preg_match('/^[a-zA-Z0-9_.-]{1,64}$/D',$name) && in_array($role,['user','admin'],true),'Invalid username or role.');
    demand(!scalar('SELECT id FROM users WHERE username=?',[$name]),'Username already exists.');
    query("INSERT INTO users(username,type,password_hash,role) VALUES(?,'user',?,?)",[$name,account_password_hash($password),$role]);
    return (int)db()->lastInsertId();
}
