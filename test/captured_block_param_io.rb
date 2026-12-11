# spinel: gc-stress
require "tmpdir"

def keep(&b) = b
def pick(s) = ARGV.empty? ? s : 1

TMP = Dir.mktmpdir
A = File.join(TMP, "a")
B = File.join(TMP, "b")
D = File.join(TMP, "d")
File.write(A, "one\ntwo\n")
File.write(B, "three\n")
Dir.mkdir(D)
File.write(File.join(D, "x"), "")
File.write(File.join(D, "y"), "")

def poly_each_char(s); r = []; pick(s).each_char { |c| r << keep { c } }; r.map(&:call); end
def poly_each_char_local(s); r = []; pick(s).each_char { |c; y| y = c; r << keep { y } }; r.map(&:call); end
def poly_each_byte(s); r = []; pick(s).each_byte { |c| r << keep { c } }; r.map(&:call); end
def poly_each_byte_local(s); r = []; pick(s).each_byte { |c; y| y = c; r << keep { y } }; r.map(&:call); end
def poly_each_codepoint(s); r = []; pick(s).each_codepoint { |c| r << keep { c } }; r.map(&:call); end
def file_open_local; r = []; [A, B].each { |n| File.open(n) { |f; y| y = n; r << keep { y } } }; r.map { |q| File.basename(q.call) }; end
def file_open_body_local; r = []; [A, B].each { |n| File.open(n) { |f| z = n; r << keep { z } } }; r.map { |q| File.basename(q.call) }; end
def dir_open_kept; r = []; [TMP, D].each { |n| Dir.open(n) { |d| r << keep { d.path } } }; r.map(&:call) == [TMP, D]; end
def dir_open_local; r = []; [TMP, D].each { |n| Dir.open(n) { |d; y| y = n; r << keep { y } } }; r.map(&:call) == [TMP, D]; end
def file_each_line_local; r = []; File.open(A) { |f| f.each_line { |l; y| y = l; r << keep { y } } }; r.map(&:call); end
def file_each_line_body_local; r = []; File.open(A) { |f| f.each_line { |l| z = l; r << keep { z } } }; r.map(&:call); end
def file_each_line_unread_local; r = []; File.open(A) { |f| f.each_line { |l; y| r << y; y = l } }; r; end
def file_each_char_local; r = []; File.open(B) { |f| f.each_char { |c; y| y = c; r << keep { y } } }; r.map(&:call); end
def file_each_byte_local; r = []; File.open(B) { |f| f.each_byte { |c; y| y = c; r << keep { y } } }; r.map(&:call); end
def dir_each_child_local; r = []; Dir.open(D) { |d| d.each_child { |e; y| y = e; r << keep { y } } }; r.map(&:call).sort; end
def dir_each_child_body_local; r = []; Dir.open(D) { |d| d.each_child { |e| z = e; r << keep { z } } }; r.map(&:call).sort; end
def argf_each_line_local; ARGV.replace([A]); r = []; ARGF.each_line { |l; y| y = l; r << keep { y } }; r.map(&:call); end
def dir_chdir_local; r = []; [1, 2].each { |i| Dir.chdir(TMP) { |d; y| y = i; r << keep { y } } }; r.map(&:call); end
def dir_chdir_body_local; r = []; [1, 2].each { |i| Dir.chdir(TMP) { |d| z = i; r << keep { z } } }; r.map(&:call); end
def dir_chdir_unread_local; r = []; [1, 2].each { |i| Dir.chdir(TMP) { |d; y| w = y; y = i; r << w } }; r; end
def dir_chdir_param; r = []; [TMP, D].each { |n| Dir.chdir(n) { |d| r << lambda { d } } }; r.map(&:call) == [TMP, D]; end
def dir_chdir_break_local = Dir.chdir(TMP) { |d; y| y = 1; [1].each { }; break [d == TMP, y] }
def dir_chdir_return_local = Dir.chdir(TMP) { |d; y| y = 2; return [d == TMP, y] }

$stdout.flush
p poly_each_char("ab"), poly_each_char_local("ab")
p poly_each_byte("ab"), poly_each_byte_local("ab"), poly_each_codepoint("ab")
p file_open_local, file_open_body_local, dir_open_kept, dir_open_local
p file_each_line_local, file_each_line_body_local, file_each_line_unread_local
p file_each_char_local, file_each_byte_local
p dir_each_child_local, dir_each_child_body_local
p argf_each_line_local
p dir_chdir_local, dir_chdir_body_local, dir_chdir_unread_local, dir_chdir_param
p dir_chdir_break_local, dir_chdir_return_local
[File.join(D, "x"), File.join(D, "y"), A, B].each { |f| File.delete(f) }
Dir.rmdir(D)
Dir.rmdir(TMP)
