# A Symbol in a discarded arm supplies no ID. A compiled arm does,
# even if the program never takes it.
if false
  p :dead_removal_name_xyz
  [].map(&:dead_removal_name_xyz)
end
if ARGV.size > 99
  [].map(&:live_removal_name_xyz)
end
# CRuby folds a bare predicate and emits a parenthesized one.
if :bare_removal_predicate_xyz
  1
end
unless (:wrapped_removal_predicate_xyz)
  2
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
begin
  class Names
    remove_method "bare_removal_predicate_xyz", :last
  end
rescue NameError => e
  p e.name
end
begin
  class Names
    remove_method "wrapped_removal_predicate_xyz", :last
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

# A logical predicate still branches directly on its operands.
if :compound_removal_name_xyz && true
  1
end
begin
  class Names
    remove_method "compound_removal_name_xyz", :last
  end
rescue NameError => e
  p e.name
end

# The frame is grafted at once, but only the second removal has
# reached the eval that compiles the Symbol.
class Names
  begin
    remove_method "eval_removal_name_xyz", :last
  rescue NameError => e
    p e.name
  end
  class_eval("def eval_body = :eval_removal_name_xyz")
  begin
    remove_method "eval_removal_name_xyz", :last
  rescue NameError => e
    p e.name
  end
end

# The inventory of definitions includes future evals. A generated
# writer, on the other hand, has an ID once its declaration runs.
class Source
  attr_writer :writer_source_xyz
end
begin
  class Names
    remove_method "later_def_eval_xyz", :last
  end
rescue NameError => e
  p e.name
end
class Names
  class_eval("def later_def_eval_xyz = 1")
end
begin
  class Names
    remove_method "writer_source_xyz=", :last
  end
rescue NameError => e
  p e.name
end
