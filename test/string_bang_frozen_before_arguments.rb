# strip!, lstrip!, rstrip!, chomp!, gsub!, delete_prefix! and
# delete_suffix! test a frozen receiver before they read an argument, as
# CRuby's do: a frozen String is their FrozenError, whatever the argument
def t
  yield
rescue => e
  e.class
end
s = "ab  c "
p t { s.strip!(1) }
p t { s.lstrip!("UTF-8") }
p t { s.rstrip!(nil) }
p t { s.chomp!(1) }
p t { s.gsub!(1, 1) }
p t { s.delete_prefix!(1) }
p t { s.delete_suffix!(:a) }
d = +"ab  c "
p t { d.strip!(1) }
p t { d.chomp!(1) }
p t { d.delete_prefix!(1) }
# a boxed receiver too
v = [s, 1][ARGV.size]
p t { v.strip!(1) }
p t { v.chomp!(1) }
w = [d, 1][ARGV.size]
p t { w.strip!(1) }
p w.chomp!("c ")
p w
