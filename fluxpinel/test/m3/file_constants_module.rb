p File::Constants.class, File::Constants.name
p IO.ancestors.first(3), File.ancestors.first(4)
p File.include?(File::Constants), IO.include?(File::Constants)
p File::Constants::RDONLY, File::Constants::LOCK_EX == File::LOCK_EX
p File::RDWR == IO::RDWR, File::Constants.const_get(:CREAT) == File::CREAT
p File::Constants.constants.include?(:FNM_PATHNAME), File.constants.include?(:SEPARATOR)
p File::Constants.instance_methods
