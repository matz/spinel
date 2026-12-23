def reducer(state, action)
  case action
  in { type: :inc, by: }
    state.merge(count: state[:count] + by)
  end
end
actions = [{ type: :inc, by: 5 }]
p actions.reduce({ count: 0 }) { |s, a| reducer(s, a) }
p actions.each_with_object([{ count: 0 }]) { |a, acc| acc << reducer(acc.last, a) }
def f(h) = h.is_a?(Hash) ? { "k" => 1, :z => 2 } : {}
p [1].reduce({ a: 0 }) { |s, x| f(s) }
p [1, 2].inject({ a: 0 }) { |s, x| s.merge("k#{x}" => x) }
p [1, 2].reduce({ a: 0 }) { |s, x| s.merge(b: x) }
p [3].reduce({}) { |h, x| h.merge(x => x * 2) }
