# The hook comes from a module Object mixes in, and is defined after the first call.
def ask(x)
  p x.zork(1)
rescue NoMethodError => e
  puts e.message
end
[5, "s"].each { |x| ask(x) }

module Hook
  def method_missing(n, *a) = [:hook, n, a]
end

class Object
  include Hook
end
[5, "s", nil, [2]].each { |x| ask(x) }
