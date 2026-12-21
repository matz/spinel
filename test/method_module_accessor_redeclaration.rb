# A module declaration retains its own location even when another version can run.
module M
  attr_reader :x
  attr_reader :x if ARGV.empty?
end
class C
  include M
end
p C.new.method(:x).source_location
