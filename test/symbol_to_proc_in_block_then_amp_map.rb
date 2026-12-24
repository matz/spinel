class R; attr_reader :n; def initialize(n) = @n = n; end
rs = [R.new(1), R.new(3)]
f = nil
[:n].each { |s| f = s.to_proc }
p rs.map(&f).class
p rs.map(&f).size rescue p $!.class
