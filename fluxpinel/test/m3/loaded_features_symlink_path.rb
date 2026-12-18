# require of an absolute path through a symlink enters the expanded path
# in $LOADED_FEATURES and __FILE__, while deduplicating by realpath and
# keeping __dir__ and require_relative on the real directory.
require "tmpdir"

Dir.mktmpdir do |dir|
  base = File.realpath(dir)
  real_sub = File.join(base, "real_dir")
  link_sub = File.join(base, "link_dir")
  Dir.mkdir(real_sub)
  File.symlink(real_sub, link_sub)

  f_real = File.join(real_sub, "mod.rb")
  f_link = File.join(link_sub, "mod.rb")
  sub_real = File.join(real_sub, "sub.rb")
  File.write(sub_real, "$sub_file = __FILE__\n")
  File.write(f_real, "$n = ($n || 0) + 1; $f = __FILE__; $d = __dir__; require_relative \"sub\"\n")

  r1 = require f_link
  r2 = require f_real
  p [:first, r1, r2, $n, $f == f_link, $d == real_sub, $sub_file == sub_real,
     $LOADED_FEATURES.include?(f_link), $LOADED_FEATURES.include?(f_real)]

  del_real = $LOADED_FEATURES.delete(f_real)
  r3 = require f_link
  del_link = $LOADED_FEATURES.delete(f_link)
  r4 = require f_link
  p [:reload, del_real.nil?, r3, del_link == f_link, r4, $n]

  # Reverse order: require realpath first, then symlink, then delete realpath and require symlink
  f2_real = File.join(real_sub, "rev.rb")
  f2_link = File.join(link_sub, "rev.rb")
  File.write(f2_real, "$rev = ($rev || 0) + 1; $rev_file = __FILE__\n")
  p [:rev1, require(f2_real), require(f2_link), $rev, $rev_file == f2_real]
  $LOADED_FEATURES.delete(f2_real)
  p [:rev2, require(f2_link), require(f2_real), $rev, $rev_file == f2_link,
     $LOADED_FEATURES.include?(f2_link), $LOADED_FEATURES.include?(f2_real)]

  # Autoload through a symlinked absolute path: unload, delete symlink path, reload
  af_real = File.join(real_sub, "auto_sym.rb")
  af_link = File.join(link_sub, "auto_sym.rb")
  File.write(af_real, "module AutoSym; V = 1; end\n")
  Object.autoload(:AutoSym, af_link)
  v1 = AutoSym::V
  Object.send(:remove_const, :AutoSym)
  del_a = $LOADED_FEATURES.delete(af_link)
  File.write(af_real, "module AutoSym; V = 2; end\n")
  Object.autoload(:AutoSym, af_link)
  p [:autoload, v1, del_a == af_link, Object.autoload?(:AutoSym) == af_link, AutoSym::V]
end
