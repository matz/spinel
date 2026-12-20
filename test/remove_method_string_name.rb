# A Symbol in a discarded arm supplies no ID. A compiled arm does,
# even if the program never takes it.
if false
  p :dead_removal_name_xyz
end
if ARGV.size > 99
  p :live_removal_name_xyz
end
# An uncalled method still contributes its literal before pruning.
def unused_body = :unused_removal_name_xyz
class Names
  def last = 1
end
begin
  class Names
    remove_method "dead_removal_name_xyz", :last
  end
rescue NameError => e
  p e.name
end
begin
  class Names
    remove_method "live_removal_name_xyz", :last
  end
rescue NameError => e
  p e.name
end
begin
  class Names
    remove_method "unused_removal_name_xyz", :last
  end
rescue NameError => e
  p e.name
end
# Punctuation can have an ID at startup. A dynamic Symbol alone
# does not give a new spelling a permanent ID.
keep = "dynamic_removal_name_xyz".to_sym
begin
  class Names
    remove_method "&&", :last
  end
rescue NameError => e
  p e.name
end
begin
  class Names
    remove_method "dynamic_removal_name_xyz", :last
  end
rescue NameError => e
  p e.name
end
p keep, Names.new.last
