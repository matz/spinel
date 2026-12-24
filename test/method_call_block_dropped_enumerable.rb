a = [3, 1, 2]
p a.method(:min_by).call { |x| -x }
p({a: 1, b: 2}.method(:filter_map).call { |k, v| k if v > 1 })
p a.method(:sort_by).call { |x| -x }
