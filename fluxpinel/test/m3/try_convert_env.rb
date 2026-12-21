def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

show("Hash.try_convert(ENV) class") { Hash.try_convert(ENV).class }
show("Hash.try_convert(ENV) matches ENV.to_hash") { Hash.try_convert(ENV) == ENV.to_hash }
show("Hash.try_convert(ENV) is a copy") { Hash.try_convert(ENV).equal?(ENV) }
show("Array.try_convert(ENV)") { Array.try_convert(ENV) }
show("String.try_convert(ENV)") { String.try_convert(ENV) }
show("ENV.respond_to?(:to_str)") { ENV.respond_to?(:to_str) }

class PrivateHash
  private def to_hash = { p: 1 }
end
show("private to_hash") { Hash.try_convert(PrivateHash.new) }

class SaysNo
  def respond_to?(name, include_all = false)
    name == :to_hash ? false : super
  end

  def to_hash = { q: 1 }
end
show("respond_to? says no") { Hash.try_convert(SaysNo.new) }
