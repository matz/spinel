# A super in a method that the program gives to a builtin class goes on past the class
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError => e; "#{e.class} #{e.message[/\A[^\n]*/].gsub(/0x\h+/, "")}"; end).inspect}")
class Mutex; def lock = super; end
t("Mutex#lock") { Mutex.new.lock.class }
class Queue; def push(x) = super; def size = super + 1; end
t("Queue#push") { Queue.new.push(1).class }
t("Queue#size") { Queue.new.size }
class String; def upcase = super; end
t("String#upcase") { "a".upcase }
t("Array#first") { [1].first }
class Hash; def fetch(k) = super; end
t("Hash#fetch") { { a: 1 }.fetch(:a) }
class Integer; def succ = super; def ceil(*) = super; end
t("Integer#succ") { 1.succ }
class IO; def fileno = super; end
t("IO#fileno") { $stdout.fileno }
class File; def size = super; def read(*) = super; end
t("File#size") { File.open(__FILE__) { |f| f.size } }
t("File#read") { File.open(__FILE__) { |f| f.read(3) } }
class Fiber; def resume(*) = super; end
t("Fiber#resume") { Fiber.new { 1 }.resume }
class Range; def first(*) = super; end
class Thread; def value = super; end
t("Thread#value") { Thread.new { 1 }.value }
class Time; def year = super; end
t("Time#year") { Time.now.year.class }
class Proc; def call(*) = super; end
t("Proc#call") { proc { 1 }.call }
class Regexp; def match?(x) = super; end
t("Regexp#match?") { /a/.match?("a") }
t("Array first") { [4].first }
