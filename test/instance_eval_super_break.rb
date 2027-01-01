# break inside a block forwarded through super(&blk) in an overridden
# instance_eval or instance_exec unwinds out of the caller's call.
class Base
  def tag = :base
end

class SubSuper < Base
  def tag = :sub_super

  def instance_eval(&blk)
    [:wrapped_sub, super(&blk)]
  end

  def instance_exec(*args, &blk)
    [:wrapped_exec, super(*args, &blk)]
  end
end

class SubFixed < Base
  def tag = :sub_fixed

  def instance_exec(a, &blk)
    [:wrapped_fixed, super(a, &blk)]
  end
end

class SubTail < Base
  def tag = :sub_tail

  def instance_eval(&blk)
    super(&blk)
  end
end

class SubEnsure < Base
  def tag = :sub_ensure

  def instance_eval(&blk)
    begin
      [:wrapped_ensure, super(&blk)]
    ensure
      p :ensured
    end
  end
end

flag = ARGV.empty?
p SubSuper.new.instance_eval { break 42 }
p SubSuper.new.instance_eval { next 42 }
p SubSuper.new.instance_eval { tag }
p SubSuper.new.instance_eval { break 42 if flag; tag }
p SubSuper.new.instance_eval { break 42 if !flag; tag }
p [Base.new, SubSuper.new].map { |o| o.instance_eval { break 42 } }
p [Base.new, SubSuper.new].map { |o| o.instance_eval { tag } }
p [Base.new, SubSuper.new].map { |o| o.instance_eval { next 42 } }
p SubSuper.new.instance_exec(10) { |x| break x + 1 }
p SubSuper.new.instance_exec(10) { |x| next x + 1 }
p SubSuper.new.instance_exec(10) { |x| [tag, x] }
p [Base.new, SubSuper.new].map { |o| o.instance_exec(10) { |x| break x + 1 } }
p SubFixed.new.instance_exec(10) { |x| break x + 2 }
p SubFixed.new.instance_exec(10) { |x| next x + 2 }
p SubTail.new.instance_eval { break 99 }
p SubTail.new.instance_eval { tag }
p SubEnsure.new.instance_eval { break 77 }
