# fcntl, sysseek, flock and advise with a splat, on a typed IO and on one held
# in a mixed value, where the program has no method of those names.
def t(label)
  r = begin; yield; rescue StandardError, NotImplementedError => e; "#{e.class}: #{e.message}"; end
  puts "#{label}: #{r.inspect}"
end
def list(*a) = a

f = File.open(__FILE__)
x = [f, 1][ARGV.size]
t("fcntl") { f.fcntl(*list(1)) }
t("fcntl 2") { f.fcntl(*list(2, 0)); f.fcntl(1, *list) }
t("fcntl String") { f.fcntl(*list(1, "abcd")) }
t("fcntl 0") { f.fcntl(*list) }
t("fcntl 3") { f.fcntl(*list(1, 2, 3)) }
t("sysseek") { [f.sysseek(*list(3)), f.sysseek(*list(2, :CUR)), f.sysseek(0, *list)] }
t("sysseek 3") { f.sysseek(1, *list(2, 3)) }
t("flock") { [f.flock(*list(File::LOCK_SH)), f.flock(*list(File::LOCK_UN))] }
t("flock 2") { f.flock(*list(1, 2)) }
t("advise") { f.advise(*list(:normal, nil, 0)) }
t("advise unknown") { f.advise(:bogus, *list(0)) }
t("advise 4") { f.advise(*list(:normal, 0, 0, 0)) }

t("boxed fcntl") { x.fcntl(*list(1)) }
t("boxed fcntl 2") { x.fcntl(*list(2, 1)); x.fcntl(1, *list) }
t("boxed fcntl String") { x.fcntl(*list(1, "abcd")) }
t("boxed fcntl 0") { x.fcntl(*list) }
t("boxed fcntl 3") { x.fcntl(*list(1, 2, 3)) }
t("boxed sysseek") { [x.sysseek(*list(3)), x.sysseek(*list(2, :CUR)), x.sysseek(0, *list)] }
t("boxed flock") { [x.flock(*list(File::LOCK_SH)), x.flock(*list(File::LOCK_UN))] }
t("boxed flock 2") { x.flock(*list(1, 2)) }
t("boxed advise") { x.advise(*list(:normal, nil, 0)) }
t("boxed advise unknown") { x.advise(:bogus, *list(0)) }
