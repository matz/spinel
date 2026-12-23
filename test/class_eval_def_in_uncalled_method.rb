class T; def z = 0; end
def patch = T.class_eval { def z = 1 }
p T.new.z
if ARGV.size > 3
  patch
end
p T.new.z
