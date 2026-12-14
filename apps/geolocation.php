<?php
// Local city lookup from worldcities-mini.csv (UTF-8, no BOM)
// Format: City;Latitude;Longitude
// Example: Aachen;50.7762;6.0838

function find_city($city) {
    $filename = dirname(__FILE__) . '/worldcities-mini.csv';

    if (!is_file($filename)) {
        return false;
    }

    $handle = fopen($filename, 'r');
    if (!$handle) {
        return false;
    }

    $search = trim($city);
    $result = false;

    while (($line = fgets($handle)) !== false) {
        $parts = explode(';', trim($line));

        if (count($parts) < 3) {
            continue;
        }

        $name = trim($parts[0]);
        $lat = trim($parts[1]);
        $lon = trim($parts[2]);

        // Case-insensitive city comparison
        if (strcasecmp($name, $search) === 0) {
            if (!is_numeric($lat) || !is_numeric($lon)) {
                continue;
            }

            $result = array(
                'name' => $name,
                'latitude' => (float)$lat,
                'longitude' => (float)$lon,
                'country' => ''
            );

            break;
        }
    }

    fclose($handle);
    return $result;
}
?>