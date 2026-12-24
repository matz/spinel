module H
  def inherited(k) = puts("H hook #{k}")
end
class Base; end
Base.extend(H)
class Y < Base; end
puts "done"
