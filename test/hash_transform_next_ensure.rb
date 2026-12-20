# frozen_string_literal: true

answer = { 1 => true, :other => false }.transform_values do |first|
  begin
    next "a" * 3 if first
    "b" * 4
  ensure
    GC.start
    +"ensure allocates"
  end
end
p answer

# The ensure sees earlier moves, but the current key stays until
# the block has chosen its final value.
h = {a: 1, d: 2}
h.transform_keys! do |key|
  begin
    next :b
  ensure
    p h
    next :c
  end
end
p h
