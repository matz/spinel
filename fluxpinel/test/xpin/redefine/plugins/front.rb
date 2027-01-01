Front = Module.new { define_method(:twice) { super() + 1 } }
Acc.front(Front)
