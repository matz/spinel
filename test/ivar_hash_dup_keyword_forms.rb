# A Hash passed by keyword reaches a dup that gets an Integer: the keyword
# default a bare super passes on, the Array a keyword parameter returns an
# element of, and the positional arguments of a program's own self.new.
module Bare
  class A
    def initialize(input_data: {"note" => "joined"}, session: nil)
      @d = input_data
    end
    def go
      d = @d.dup
      d.merge!("n" => 1)
      d.size
    end
  end
  class B < A
    def initialize(session:)
      super
    end
  end
end
p Bare::B.new(session: "s").go
p Bare::A.new(input_data: {"x" => 2}).go

def head(items:) = items.first
d = head(items: [{"note" => "joined"}]).dup
d.merge!("n" => 1)
p d.size
d = head(items: [{"x" => 2}]).dup
d.merge!("n" => 1)
p d.size

module Loose
  class K
    def self.new(data, n)
      super(input_data: data, session: n)
    end
    def initialize(input_data:, session:)
      @d = input_data
    end
    def go
      d = @d.dup
      d.merge!("n" => 1)
      d.size
    end
  end
end
p Loose::K.new({"note" => "joined"}, 7).go
p Loose::K.new({"x" => 2}, 8).go
