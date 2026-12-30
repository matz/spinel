# A file that no require on a live path loads declares nothing: its
# Pack::Time does not make Time a module.
if defined?(NoSuchConstant)
  require_relative "class_name_in_unloaded_file_lib/inner"
end

class Time
  def year_name = "year #{year}"
end
p Time.at(0).utc.year_name, defined?(Pack)
