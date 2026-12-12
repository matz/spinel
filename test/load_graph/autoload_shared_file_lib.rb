$shared_seen = [[:inside, defined?(SharedA), defined?(SharedB)]]
SharedA = 1
SharedB = 2
$shared_seen << [:assigned, defined?(SharedA), defined?(SharedB)]
