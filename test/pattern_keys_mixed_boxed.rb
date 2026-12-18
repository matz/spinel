class Mixed
  def deconstruct_keys(keys)
    block_given? ? yield : {a: 1, "extra" => 2}
  end
end
case Mixed.new
in {a:} then p a
end
