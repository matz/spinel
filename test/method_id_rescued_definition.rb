# The class body runs, but a rescue can skip the definition.
class Host
  begin
    raise "skip" if ARGV.empty?
    define_singleton_method("late_id_xyz") { 1 }
  rescue RuntimeError
  end
end

class Missing
  begin
    remove_method "late_id_xyz"
  rescue NameError => e
    p e.name
  end
end

class Host
  define_singleton_method("late_id_xyz") { 2 }
end

class Missing
  begin
    remove_method "late_id_xyz"
  rescue NameError => e
    p e.name
  end
end
