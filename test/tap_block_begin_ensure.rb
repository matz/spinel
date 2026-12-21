# A begin with an ensure in a block run once (tap, or a proc the class
# body calls, which runs as one), with or without a visibility word.
class EnsVisE
  proc { begin; private; ensure; puts "e"; end }.call
  def e = 4
end
p((EnsVisE.new.e rescue :priv))
class EnsVisF
  private
  proc { begin; public; ensure; nil; end }.call
  def f = 5
end
p((EnsVisF.new.f rescue :priv))
5.tap do
  begin
    puts "x"
  ensure
    puts "e"
  end
end
p(5.tap do begin; 1; ensure; nil; end end)
r = 6.tap do |v|
  begin
    puts v
  ensure
    puts "done"
  end
end
p r
p(7.tap { |v| begin; next if v > 1; puts "no"; ensure; puts "ens"; end })
