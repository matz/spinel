# A header that reopens a class an autoload registered: the class has the
# file's methods and the header's, and a method the file defines on another
# class is there too.
class RegionAk; end
autoload :RegionAuto, File.join(__dir__, "region_autoload_other_lib")
class RegionAuto; def own = :own; end
p RegionAuto.new.lib, RegionAuto.new.own, RegionAuto.k, RegionAk.new.m
