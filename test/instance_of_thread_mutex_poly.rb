m = Mutex.new
q = Queue.new
a = [m, q, 1, "s"]
a.each { |x| p [x.instance_of?(Mutex), x.instance_of?(Queue)] }
