p [1].map { |i| next i, k: p(:arg) }
p proc { next 1, k: 2 }.call
p lambda { next 1, *[2], k: 3 }.call
p Fiber.new { next 1, k: 2 }.resume
p [1].map { begin; next 1, k: 2; ensure; p :ensure; end }
[{}, {k: 2}].each do |kw|
  p [1].map { next 1, **kw }
end
[1].each { next 1, k: p(:discarded) }
p [1].map { next 1, **(raise "skipped") unless ARGV.empty?; 2 }
begin
  p [1].map { next 1, **(p :key; raise "boom") }
rescue RuntimeError => e
  p e.message
end
begin
  p [1].map { next 1, **nil.missing }
rescue NoMethodError => e
  p e.name
end
