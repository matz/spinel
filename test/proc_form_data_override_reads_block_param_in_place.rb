# As proc_form_struct_override_reads_block_param_in_place, for a Data class
D = Data.define(:x) do
  def run(n, &b)
    yield n
    [1].each { b.call(x + n) }
    :d
  end
end
class E < D
  def run(n)
    yield n * 2
    :e
  end
end
d = D.new(x: 9)
p d.run(1) { |v| p v }
p E.new(x: 3).x
p E.new(x: 3).run(4) { |v| p v }
