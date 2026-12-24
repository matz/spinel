module A
  X = 1
end
def tr(n); puts "eval #{n}"; A; end
x = tr(1)::X
p x
tr(2)::X
y = (tr(3)::X)
p y
z = [tr(4)::X]
p z
$o = nil
p $o::X rescue p $!.class
