# `Class.new(Range)` without a block makes its class at run time, and no
# class of the program's own stands for it, so it is refused where it is
# written; `class Span < Range` and the block form are supported.
# spinel: reject-subclass: Class.new(Range) without a block is not supported yet
Span = Class.new(Range)
p Span.new(1, 5).to_a
