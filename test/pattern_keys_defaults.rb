class Keyed
  def deconstruct_keys(keys, extra = 9)
    block_given? ? yield : {a: extra}
  end
end
case Keyed.new
in {a:} then p a
end
[Keyed.new, nil].each do |v|
  case v
  in {a:} then p a
  else p :no
  end
end
