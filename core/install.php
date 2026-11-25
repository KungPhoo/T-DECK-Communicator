<?php
function install(string $op): void {
    global $privateDir,$config;
    $keyPath="$privateDir/setup.key";
    demand(is_readable($keyPath),'Create setup.key in the private directory before installation.',503);
    if($op!=='install'){
        group('Install Communicator');
        control('password','setup_key',tr('Setup key'));
        line_input('host','MySQL host','localhost');line_input('database','Database name','communicator');
        line_input('db_user','Database user');control('password','db_pass',tr('Database password'));
        line_input('admin_name','Administrator username');control('password','admin_password',tr('Administrator password'));
        line_input('reset','To replace existing Communicator tables, enter the database name');
        action('install','Install');return;
    }
    $key=trim(file_get_contents($keyPath));
    demand(strlen($key)>=16 && hash_equals($key,password_field('setup_key')),'Invalid setup key.',403);
    $host=field('host',253);$database=field('database',64);
    demand(preg_match('/^[a-zA-Z0-9.:-]+$/D',$host) && preg_match('/^[a-zA-Z0-9_]+$/D',$database),'Invalid host or database.');
    $admin=field('admin_name',64);$password=password_field('admin_password');
    demand(preg_match('/^[a-zA-Z0-9_.-]+$/D',$admin) && strlen($password)>=12 && strlen($password)<=72,'Invalid administrator name or password length.');
    $config=['dsn'=>"mysql:host=$host;dbname=$database;charset=utf8mb4",'db_user'=>field('db_user',128),'db_pass'=>password_field('db_pass')];
    try{$pdo=connection($config);}catch(PDOException $e){
        if(($e->errorInfo[1]??0)!==1049)throw $e;
        $server=connection(array_merge($config,['dsn'=>"mysql:host=$host;charset=utf8mb4"]));
        $server->exec("CREATE DATABASE `$database` CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci");
    }
    $tables=['message_usage','settings','favorites','unread_messages','messages','room_members','rooms','users'];
    $existing=array_intersect($tables,query('SHOW TABLES')->fetchAll(PDO::FETCH_COLUMN));
    demand(!$existing || field('reset',64,false)===$database,'Tables exist. Confirm replacement by entering the database name.',409);
    foreach($existing as $t)db()->exec("DROP TABLE `$t`");
    foreach(explode(';',file_get_contents(__DIR__.'/schema.sql')) as $ddl)if(trim($ddl)!=='')db()->exec(trim($ddl).' DEFAULT CHARSET=utf8mb4');
    db()->beginTransaction();
    query("INSERT INTO users(username,type) VALUES('@system','app')");
    $id=create_user($admin,$password,'admin');
    housekeeping();db()->commit();
    rebuild_cache();
    write_private('config.php',"<?php\nreturn ".var_export($config,true).";\n");
    unlink($keyPath);
    if(is_writable(__DIR__))unlink(__FILE__);
    group('Installation complete');p(tr('Sign in to review Settings.'));
    hidden_input('room_id',room_for($id,'settings'));login_form();
}
