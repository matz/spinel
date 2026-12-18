# A store through an attr_reader of a receiver of more than 32 classes widens the row of each
# class, the last ones included.

class C0; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C1; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C2; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C3; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C4; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C5; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C6; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C7; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C8; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C9; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C10; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C11; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C12; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C13; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C14; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C15; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C16; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C17; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C18; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C19; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C20; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C21; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C22; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C23; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C24; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C25; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C26; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C27; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C28; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C29; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C30; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C31; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C32; attr_reader :tbl; def initialize(t) = (@tbl = t); end
class C33; attr_reader :tbl; def initialize(t) = (@tbl = t); end

def mutate(w) = w.tbl[:arr][0] = :sym

objs = [
  C0.new({ arr: [0] }),
  C1.new({ arr: [1] }),
  C2.new({ arr: [2] }),
  C3.new({ arr: [3] }),
  C4.new({ arr: [4] }),
  C5.new({ arr: [5] }),
  C6.new({ arr: [6] }),
  C7.new({ arr: [7] }),
  C8.new({ arr: [8] }),
  C9.new({ arr: [9] }),
  C10.new({ arr: [10] }),
  C11.new({ arr: [11] }),
  C12.new({ arr: [12] }),
  C13.new({ arr: [13] }),
  C14.new({ arr: [14] }),
  C15.new({ arr: [15] }),
  C16.new({ arr: [16] }),
  C17.new({ arr: [17] }),
  C18.new({ arr: [18] }),
  C19.new({ arr: [19] }),
  C20.new({ arr: [20] }),
  C21.new({ arr: [21] }),
  C22.new({ arr: [22] }),
  C23.new({ arr: [23] }),
  C24.new({ arr: [24] }),
  C25.new({ arr: [25] }),
  C26.new({ arr: [26] }),
  C27.new({ arr: [27] }),
  C28.new({ arr: [28] }),
  C29.new({ arr: [29] }),
  C30.new({ arr: [30] }),
  C31.new({ arr: [31] }),
  C32.new({ arr: [32] }),
  C33.new({ arr: [33] }),
]
objs.each { |o| mutate(o) }
objs.each { |o| p o.tbl }
