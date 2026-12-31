require_relative "idname"
p CextIdName.unknown
p CextIdName.known(:"")
p CextIdName.known(:area)
p CextIdName.known("part_#{3}".to_sym)
p CextIdName::UNKNOWN
