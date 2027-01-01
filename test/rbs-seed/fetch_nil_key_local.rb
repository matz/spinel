def optional_names_for_fetch(x) = x
def lookup(k)
  log = []
  r = optional_names_for_fetch(k == 0 ? nil : {"a" => +"x"})
  key = nil
  x = r.fetch(key) { |*args| log << args; args[0] }
  p log
  p x
rescue NoMethodError
  puts "nil receiver"
end
lookup(ARGV.size)
lookup(1)
