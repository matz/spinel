# Nil-typed builtin calls inside a rescue modifier return nil when they
# complete normally.

flag = ARGV.empty?

p((Mutex.new.synchronize { nil } rescue false))
p((Monitor.new.synchronize { nil } rescue false))
p((Mutex.new.synchronize { } rescue false))
p((Monitor.new.synchronize { } rescue false))
p((Mutex.new.synchronize { nil } rescue true))
p((Mutex.new.synchronize { nil } rescue (1..3)))
p((Monitor.new.synchronize { nil } rescue (1..3)))
p((Mutex.new.synchronize { nil } rescue 42))
p((Mutex.new.synchronize { nil } rescue 1.5))
p((Mutex.new.synchronize { nil } rescue :sym))
p((Mutex.new.synchronize { nil } rescue "s"))
p((Mutex.new.synchronize { nil } rescue [1]))

p((Mutex.new.synchronize { raise "boom" } rescue false))
p((Monitor.new.synchronize { raise "boom" } rescue (1..3)))

p((puts("hi") rescue false))
p((puts("hi") rescue (1..3)))
p((1.instance_exec { nil } rescue false))
p((catch(:k) { nil } rescue false))
p((("a".."z").size rescue false))

p(((begin; Mutex.new.synchronize { nil }; ensure; puts "e1"; end) rescue false))
p(((begin; Mutex.new.synchronize { nil }; ensure; puts "e2"; end) rescue "s"))
p(((Mutex.new.synchronize { nil } if flag) rescue false))
p(((case 1; in 1; Mutex.new.synchronize { nil }; end) rescue false))
p(((case 1; in 1; Mutex.new.synchronize { nil }; end) rescue "s"))

def boom = raise("x")
p((boom rescue false))
p((raise("x") rescue false))
p(((begin; boom; ensure; puts "e3"; end) rescue (1..3)))
