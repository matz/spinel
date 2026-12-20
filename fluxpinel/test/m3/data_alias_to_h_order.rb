class BeforeInclude < Data.define(:x)
  alias member_hash to_h
  include Enumerable
  def each
    yield [:z, 9]
  end
end
p BeforeInclude.new(1).member_hash
p BeforeInclude.new(1).to_h

class AfterInclude < Data.define(:x)
  include Enumerable
  def each
    yield [:z, 9]
  end
  alias member_hash to_h
end
p AfterInclude.new(1).member_hash
p AfterInclude.new(1).to_h

class ByName < Data.define(:x)
  alias_method :member_hash, :to_h
  include Enumerable
  def each
    yield [:z, 9]
  end
end
p ByName.new(2).member_hash

class Plain < Data.define(:x)
  alias member_hash to_h
  def each
    yield [:z, 9]
  end
end
p Plain.new(3).member_hash

class ChainedAlias < Data.define(:x)
  alias member_hash to_h
  include Enumerable
  def each
    yield [:z, 9]
  end
  alias again member_hash
end
p ChainedAlias.new(4).again

class DefBefore < Data.define(:x)
  define_method(:mh, instance_method(:to_h))
  include Enumerable
  def each
    yield [:z, 9]
  end
end
p DefBefore.new(1).mh

class DefAfter < Data.define(:x)
  include Enumerable
  define_method(:mh, instance_method(:to_h))
  def each
    yield [:z, 9]
  end
end
p DefAfter.new(1).mh

class DefBlock < Data.define(:x)
  define_method(:mh) { to_h }
  include Enumerable
  def each
    yield [:z, 9]
  end
end
p DefBlock.new(1).mh
