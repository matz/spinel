# A #to_json that calls JSON.generate: the inner walk has its own State, and
# the outer walk's later values get the outer State (max_nesting 0 in dump).
require "json"

$log = []

class D
  def to_json(*a)
    $log << [:d, a[0].depth, a[0].max_nesting]
    "1"
  end
end

class In
  def to_json(*a)
    $log << [:in, a[0].depth, a[0].max_nesting]
    inner = JSON.generate([D.new])
    "\"#{inner}\""
  end
end

puts JSON.generate([In.new, D.new, [D.new]])
puts JSON.dump([In.new, D.new])
$log.each { |l| p l }
