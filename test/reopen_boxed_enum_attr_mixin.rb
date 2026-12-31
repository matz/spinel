module SizeAttr
  attr_reader :size
end

class Enumerator
  prepend SizeAttr
end

module TagAttr
  attr_reader :tag
  attr_writer :val
end

class Random
  include TagAttr
end

e = [[1, 2].each, 2][ARGV.size]
p [:enum_size, e.size]

r = [Random.new(1), 2][ARGV.size]
p [:rand_resp_tag, r.respond_to?(:tag)]
p [:rand_resp_val, r.respond_to?(:val=)]
