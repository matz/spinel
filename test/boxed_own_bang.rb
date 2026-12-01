class K
  def !
    :not_k
  end
end

class N
  def !
    nil
  end
end

class Sub < K
end

class B
  def !
    true
  end
end

class F
  def !
    false
  end
end

class Plain
end

o0 = [K.new, "s"][ARGV.size]
p(!o0)
p(!!o0)

[K.new, Sub.new, N.new, B.new, F.new, Plain.new, "s", nil, false, 0].each do |o|
  v = !o
  p [v, !!o, (if !o then :truthy else :falsy end)]
end
