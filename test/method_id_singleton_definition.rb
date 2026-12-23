# A missing name becomes a Symbol only once the definition runs.
class Host
  def self.install(enabled)
    define_singleton_method("late_singleton_xyz") { :ok } if enabled
    nil
  end
end

class Missing
  def self.lookup
    remove_method "late_singleton_xyz"
  rescue NameError => e
    p e.name
  end
end

Missing.lookup
Host.install(false)
Missing.lookup
Host.install(true)
Missing.lookup
