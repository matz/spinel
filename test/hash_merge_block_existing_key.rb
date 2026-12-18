def update(h, source)
  h.merge!(source) do |k, _, v|
    p k.equal?($stored), k.equal?($incoming)
    v
  end
end
$stored = [1]
$incoming = [1]
h = {$stored => 1}
update(h, {$incoming => 2})
update({"a" => 1}, {"b" => "x"})
p h
