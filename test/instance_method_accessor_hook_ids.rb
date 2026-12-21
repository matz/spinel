# A hook can ask about a later writer before its name has an ID.
class Other; end
class Missing; end
class Maker
  def self.method_added(name)
    p name
    k = ARGV.empty? ? Missing : Other
    begin
      p k.instance_method("second_xyz=").bind_call(nil)
    rescue NameError => e
      p e.name
    end
  end
  attr_accessor "first_xyz", "second_xyz"
end
