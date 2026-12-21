# The skipped declaration must publish neither the name nor the body.
class Host
  !ARGV.empty? && define_method("skipped_definition_xyz") { :skipped }
  ARGV.empty? && define_method("installed_definition_xyz") { :installed }
  def self.remove_skipped
    remove_method "skipped_definition_xyz"
  rescue NameError => e
    p e.name
  end
end
class Missing
  def self.remove_other
    remove_method "installed_definition_xyz"
  rescue NameError => e
    p e.name
  end
end
Host.remove_skipped
Missing.remove_other
