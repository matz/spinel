/* Written by tools/no_block_gen.rb from CRuby 4.0.10: the builtin methods that do not read a block, by the
   class or module that has them; side is 1 for the methods of the class itself. */
static const struct { const char *cls; int side; const char *names; } fx_no_block[] = {
  { "Array", 0,
    " & " " * " " + " " - " " << " " <=> " " == " " [] " " []= " " append " " assoc " " at " " clear "
    " compact " " compact! " " concat " " deconstruct " " delete_at " " difference " " dig " " drop " " empty? "
    " eql? " " first " " flatten " " flatten! " " freeze " " hash " " include? " " initialize_copy " " insert "
    " inspect " " intersect? " " intersection " " join " " last " " length " " pack " " pop " " prepend "
    " push " " rassoc " " replace " " reverse " " reverse! " " rotate " " rotate! " " sample " " shift "
    " shuffle " " shuffle! " " size " " slice " " slice! " " take " " to_a " " to_ary " " to_s " " transpose "
    " union " " unshift " " values_at " " | "
  },
  { "Array", 1,
    " [] " " try_convert "
  },
  { "BasicObject", 0,
    " ! " " != " " == " " __id__ " " equal? " " initialize " " singleton_method_added "
    " singleton_method_removed " " singleton_method_undefined "
  },
  { "Binding", 0,
    " clone " " dup " " eval " " implicit_parameter_defined? " " implicit_parameter_get " " implicit_parameters "
    " local_variable_defined? " " local_variable_get " " local_variable_set " " receiver " " source_location "
  },
  { "Class", 0,
    " allocate " " attached_object " " inherited " " subclasses " " superclass "
  },
  { "Class", 1,
    " allocate "
  },
  { "Comparable", 0,
    " < " " <= " " == " " > " " >= " " between? " " clamp "
  },
  { "Complex", 0,
    " * " " ** " " + " " - " " -@ " " / " " <=> " " == " " abs " " abs2 " " angle " " arg " " coerce " " conj "
    " conjugate " " denominator " " eql? " " fdiv " " finite? " " hash " " imag " " imaginary " " infinite? "
    " inspect " " magnitude " " numerator " " phase " " polar " " quo " " rationalize " " real " " real? "
    " rect " " rectangular " " to_c " " to_f " " to_i " " to_r " " to_s "
  },
  { "Complex", 1,
    " polar " " rect " " rectangular "
  },
  { "Data", 0,
    " == " " deconstruct " " eql? " " hash " " initialize " " initialize_copy " " inspect " " members " " to_s "
  },
  { "Dir", 0,
    " children " " close " " fileno " " initialize " " inspect " " path " " pos " " pos= " " read " " rewind "
    " seek " " tell " " to_path "
  },
  { "Dir", 1,
    " [] " " children " " chroot " " delete " " empty? " " entries " " exist? " " for_fd " " getwd " " home "
    " mkdir " " pwd " " rmdir " " unlink "
  },
  { "Encoding", 0,
    " ascii_compatible? " " dummy? " " inspect " " names "
  },
  { "Encoding", 1,
    " _load " " aliases " " compatible? " " default_external " " default_external= " " default_internal "
    " default_internal= " " find " " list " " locale_charmap " " name_list "
  },
  { "Encoding::Converter", 0,
    " == " " convert " " convpath " " destination_encoding " " finish " " initialize " " insert_output "
    " inspect " " last_error " " primitive_convert " " primitive_errinfo " " putback " " replacement "
    " replacement= " " source_encoding "
  },
  { "Encoding::Converter", 1,
    " asciicompat_encoding " " search_convpath "
  },
  { "Encoding::InvalidByteSequenceError", 0,
    " destination_encoding " " destination_encoding_name " " error_bytes " " incomplete_input? "
    " readagain_bytes " " source_encoding " " source_encoding_name "
  },
  { "Encoding::UndefinedConversionError", 0,
    " destination_encoding " " destination_encoding_name " " error_char " " source_encoding "
    " source_encoding_name "
  },
  { "Enumerable", 0,
    " chain " " lazy "
  },
  { "Enumerator", 0,
    " + " " feed " " initialize_copy " " inspect " " rewind " " size "
  },
  { "Enumerator::ArithmeticSequence", 0,
    " == " " === " " begin " " end " " eql? " " exclude_end? " " hash " " inspect " " last " " size " " step "
  },
  { "Enumerator::Chain", 0,
    " initialize " " initialize_copy " " inspect " " rewind " " size "
  },
  { "Enumerator::Generator", 0,
    " initialize_copy "
  },
  { "Enumerator::Lazy", 0,
    " eager " " force " " lazy "
  },
  { "Enumerator::Product", 0,
    " initialize " " initialize_copy " " inspect " " rewind " " size "
  },
  { "Enumerator::Yielder", 0,
    " << " " to_proc " " yield "
  },
  { "Exception", 0,
    " == " " backtrace " " backtrace_locations " " cause " " detailed_message " " exception " " full_message "
    " initialize " " inspect " " message " " set_backtrace " " to_s "
  },
  { "Exception", 1,
    " to_tty? "
  },
  { "FalseClass", 0,
    " & " " === " " ^ " " inspect " " to_s " " | "
  },
  { "Fiber", 0,
    " alive? " " backtrace " " backtrace_locations " " blocking? " " inspect " " kill " " raise " " resume "
    " storage " " storage= " " to_s " " transfer "
  },
  { "Fiber", 1,
    " [] " " []= " " blocking? " " current " " current_scheduler " " scheduler " " set_scheduler " " yield "
  },
  { "File", 0,
    " atime " " birthtime " " chmod " " chown " " ctime " " flock " " lstat " " mtime " " size " " truncate "
  },
  { "File", 1,
    " absolute_path " " absolute_path? " " atime " " basename " " birthtime " " blockdev? " " chardev? "
    " ctime " " directory? " " dirname " " empty? " " executable? " " executable_real? " " exist? "
    " expand_path " " extname " " file? " " fnmatch " " fnmatch? " " ftype " " grpowned? " " identical? "
    " join " " link " " lstat " " mkfifo " " mtime " " owned? " " path " " pipe? " " readable? "
    " readable_real? " " readlink " " realdirpath " " realpath " " rename " " setgid? " " setuid? " " size "
    " size? " " socket? " " split " " stat " " sticky? " " symlink " " symlink? " " truncate " " umask "
    " world_readable? " " world_writable? " " writable? " " writable_real? " " zero? "
  },
  { "File::Stat", 0,
    " <=> " " atime " " birthtime " " blksize " " blockdev? " " blocks " " chardev? " " ctime " " dev "
    " dev_major " " dev_minor " " directory? " " executable? " " executable_real? " " file? " " ftype " " gid "
    " grpowned? " " initialize " " initialize_copy " " ino " " inspect " " mode " " mtime " " nlink " " owned? "
    " pipe? " " rdev " " rdev_major " " rdev_minor " " readable? " " readable_real? " " setgid? " " setuid? "
    " size " " size? " " socket? " " sticky? " " symlink? " " uid " " world_readable? " " world_writable? "
    " writable? " " writable_real? " " zero? "
  },
  { "Float", 0,
    " % " " * " " ** " " + " " - " " -@ " " / " " < " " <= " " <=> " " == " " === " " > " " >= " " abs "
    " angle " " arg " " ceil " " coerce " " denominator " " divmod " " eql? " " fdiv " " finite? " " floor "
    " hash " " infinite? " " inspect " " modulo " " nan? " " negative? " " next_float " " numerator " " phase "
    " positive? " " prev_float " " quo " " rationalize " " round " " to_f " " to_i " " to_int " " to_r " " to_s "
    " truncate " " zero? "
  },
  { "FrozenError", 0,
    " receiver "
  },
  { "GC", 0,
    " garbage_collect "
  },
  { "GC", 1,
    " config " " count " " disable " " enable " " latest_gc_info " " measure_total_time " " measure_total_time= "
    " start " " stat " " stat_heap " " stress " " stress= " " total_time "
  },
  { "Hash", 0,
    " < " " <= " " == " " > " " >= " " [] " " []= " " assoc " " clear " " compact " " compact! "
    " compare_by_identity " " compare_by_identity? " " deconstruct_keys " " default " " default= "
    " default_proc " " default_proc= " " dig " " empty? " " eql? " " except " " flatten " " freeze " " has_key? "
    " has_value? " " hash " " include? " " initialize_copy " " inspect " " invert " " key " " key? " " keys "
    " length " " member? " " rassoc " " rehash " " replace " " shift " " size " " slice " " store " " to_a "
    " to_hash " " to_proc " " to_s " " value? " " values " " values_at "
  },
  { "Hash", 1,
    " [] " " ruby2_keywords_hash " " ruby2_keywords_hash? " " try_convert "
  },
  { "IO", 0,
    " << " " advise " " autoclose= " " autoclose? " " binmode " " binmode? " " close " " close_on_exec= "
    " close_on_exec? " " close_read " " close_write " " closed? " " eof " " eof? " " external_encoding "
    " fcntl " " fdatasync " " fileno " " flush " " fsync " " getbyte " " getc " " gets " " initialize_copy "
    " inspect " " internal_encoding " " ioctl " " isatty " " lineno " " lineno= " " path " " pid " " pos "
    " pos= " " pread " " print " " printf " " putc " " puts " " pwrite " " read " " readbyte " " readchar "
    " readline " " readlines " " reopen " " rewind " " seek " " set_encoding " " set_encoding_by_bom " " stat "
    " sync " " sync= " " sysread " " sysseek " " syswrite " " tell " " timeout " " timeout= " " to_i " " to_io "
    " to_path " " tty? " " ungetbyte " " ungetc " " wait " " wait_priority " " wait_readable " " wait_writable "
    " write "
  },
  { "IO", 1,
    " binread " " binwrite " " read " " readlines " " select " " sysopen " " try_convert " " write "
  },
  { "Integer", 0,
    " % " " & " " * " " ** " " + " " - " " -@ " " / " " < " " << " " <= " " <=> " " == " " === " " > " " >= "
    " >> " " [] " " ^ " " abs " " allbits? " " anybits? " " bit_length " " ceil " " ceildiv " " chr " " coerce "
    " denominator " " digits " " div " " divmod " " even? " " fdiv " " floor " " gcd " " gcdlcm " " inspect "
    " integer? " " lcm " " modulo " " next " " nobits? " " numerator " " odd? " " ord " " pow " " pred "
    " rationalize " " remainder " " round " " size " " succ " " to_f " " to_i " " to_int " " to_r " " to_s "
    " truncate " " zero? " " | " " ~ "
  },
  { "Integer", 1,
    " sqrt " " try_convert "
  },
  { "Kernel", 0,
    " !~ " " <=> " " === " " Array " " Complex " " Float " " Hash " " Integer " " Pathname " " Rational "
    " String " " ` " " abort " " autoload " " autoload? " " class " " clone " " display " " dup " " eql? "
    " eval " " exec " " exit " " exit! " " extend " " fail " " format " " freeze " " frozen? " " gets " " hash "
    " initialize_clone " " initialize_copy " " initialize_dup " " inspect " " instance_of? "
    " instance_variable_defined? " " instance_variable_get " " instance_variable_set " " instance_variables "
    " is_a? " " itself " " kind_of? " " load " " method " " methods " " nil? " " object_id " " p " " pp "
    " print " " printf " " private_methods " " protected_methods " " public_method " " public_methods " " putc "
    " puts " " raise " " rand " " readline " " readlines " " remove_instance_variable " " require "
    " require_relative " " respond_to? " " respond_to_missing? " " select " " set_trace_func "
    " singleton_class " " singleton_method " " singleton_methods " " sleep " " spawn " " sprintf " " srand "
    " syscall " " system " " test " " throw " " to_s " " untrace_var " " warn "
  },
  { "Kernel", 1,
    " Array " " Complex " " Hash " " Rational " " String " " ` " " abort " " autoload " " autoload? " " eval "
    " exec " " exit " " exit! " " fail " " format " " gets " " load " " p " " print " " printf " " putc "
    " puts " " raise " " rand " " readline " " readlines " " require " " require_relative " " select "
    " set_trace_func " " sleep " " spawn " " sprintf " " srand " " syscall " " system " " test " " throw "
    " untrace_var "
  },
  { "KeyError", 0,
    " key " " receiver "
  },
  { "LocalJumpError", 0,
    " exit_value " " reason "
  },
  { "Marshal", 0,
    " dump "
  },
  { "Marshal", 1,
    " dump " " load "
  },
  { "MatchData", 0,
    " == " " [] " " begin " " bytebegin " " byteend " " byteoffset " " captures " " deconstruct "
    " deconstruct_keys " " end " " eql? " " hash " " initialize_copy " " inspect " " length " " match "
    " match_length " " named_captures " " names " " offset " " post_match " " pre_match " " regexp " " size "
    " string " " to_a " " to_s " " values_at "
  },
  { "Math", 1,
    " acos " " acosh " " asin " " asinh " " atan " " atan2 " " atanh " " cbrt " " cos " " cosh " " erf " " erfc "
    " exp " " expm1 " " frexp " " gamma " " hypot " " ldexp " " lgamma " " log " " log10 " " log1p " " log2 "
    " sin " " sinh " " sqrt " " tan " " tanh "
  },
  { "Method", 0,
    " == " " arity " " clone " " dup " " eql? " " hash " " inspect " " name " " original_name " " owner "
    " parameters " " receiver " " source_location " " super_method " " to_s " " unbind "
  },
  { "Module", 0,
    " < " " <= " " <=> " " == " " === " " > " " >= " " alias_method " " ancestors " " append_features " " attr "
    " attr_accessor " " attr_reader " " attr_writer " " autoload " " autoload? " " class_variable_defined? "
    " class_variable_get " " class_variable_set " " class_variables " " const_added " " const_defined? "
    " const_get " " const_missing " " const_set " " const_source_location " " constants " " deprecate_constant "
    " extend_object " " extended " " freeze " " include " " include? " " included " " included_modules "
    " initialize_clone " " inspect " " instance_method " " instance_methods " " method_added "
    " method_defined? " " method_removed " " method_undefined " " module_function " " name " " prepend "
    " prepend_features " " prepended " " private " " private_class_method " " private_constant "
    " private_instance_methods " " private_method_defined? " " protected " " protected_instance_methods "
    " protected_method_defined? " " public " " public_class_method " " public_constant "
    " public_instance_method " " public_instance_methods " " public_method_defined? " " refinements "
    " remove_class_variable " " remove_const " " remove_method " " ruby2_keywords " " set_temporary_name "
    " singleton_class? " " to_s " " undef_method " " undefined_instance_methods "
  },
  { "Module", 1,
    " constants " " used_modules " " used_refinements "
  },
  { "NameError", 0,
    " name " " receiver "
  },
  { "NilClass", 0,
    " & " " === " " =~ " " ^ " " inspect " " nil? " " rationalize " " to_a " " to_c " " to_f " " to_h " " to_i "
    " to_r " " to_s " " | "
  },
  { "NoMatchingPatternKeyError", 0,
    " key " " matchee "
  },
  { "NoMethodError", 0,
    " args " " private_call? "
  },
  { "Numeric", 0,
    " % " " +@ " " -@ " " <=> " " abs " " abs2 " " angle " " arg " " ceil " " clone " " coerce " " conjugate "
    " denominator " " div " " divmod " " dup " " eql? " " fdiv " " finite? " " floor " " i " " imaginary "
    " infinite? " " integer? " " magnitude " " modulo " " negative? " " nonzero? " " numerator " " phase "
    " polar " " positive? " " quo " " real " " real? " " rect " " rectangular " " remainder " " round "
    " singleton_method_added " " to_c " " to_int " " truncate " " zero? "
  },
  { "ObjectSpace", 0,
    " garbage_collect "
  },
  { "ObjectSpace", 1,
    " count_objects " " undefine_finalizer "
  },
  { "ObjectSpace::WeakKeyMap", 0,
    " [] " " []= " " clear " " getkey " " inspect " " key? "
  },
  { "ObjectSpace::WeakMap", 0,
    " [] " " []= " " include? " " inspect " " key? " " keys " " length " " member? " " size " " values "
  },
  { "Pathname", 0,
    " + " " <=> " " == " " absolute? " " add_trailing_separator " " atime " " basename " " binread " " binwrite "
    " birthtime " " chardev? " " children " " chmod " " chop_basename " " chown " " cleanpath "
    " cleanpath_aggressive " " cleanpath_conservative " " ctime " " del_trailing_separator " " directory? "
    " dirname " " empty? " " executable? " " executable_real? " " exist? " " expand_path " " extname " " file? "
    " fnmatch " " fnmatch? " " freeze " " ftype " " grpowned? " " has_trailing_separator? " " hash "
    " initialize " " inspect " " join " " lchmod " " lchown " " lstat " " lutime " " make_link " " make_symlink "
    " mkpath " " mountpoint? " " mtime " " owned? " " parent " " pipe? " " plus " " prepend_prefix " " read "
    " readable? " " readable_real? " " readlines " " readlink " " realdirpath " " realpath " " relative? "
    " relative_path_from " " rename " " root? " " setgid? " " setuid? " " size " " size? " " socket? " " split "
    " split_names " " stat " " sticky? " " sub_ext " " symlink? " " sysopen " " to_s " " truncate " " unlink "
    " utime " " world_readable? " " world_writable? " " writable? " " writable_real? " " write " " zero? "
  },
  { "Proc", 0,
    " << " " == " " === " " >> " " [] " " arity " " call " " clone " " curry " " dup " " eql? " " hash "
    " inspect " " lambda? " " parameters " " ruby2_keywords " " source_location " " to_proc " " to_s " " yield "
  },
  { "Process", 1,
    " _fork " " abort " " argv0 " " clock_getres " " clock_gettime " " daemon " " detach " " egid " " egid= "
    " euid " " euid= " " exec " " exit " " exit! " " getpgid " " getpgrp " " getpriority " " getrlimit "
    " getsid " " gid " " gid= " " groups " " groups= " " initgroups " " kill " " last_status " " maxgroups "
    " maxgroups= " " pid " " ppid " " setpgid " " setpgrp " " setpriority " " setproctitle " " setrlimit "
    " setsid " " spawn " " uid " " uid= " " wait " " wait2 " " waitall " " waitpid " " waitpid2 " " warmup "
  },
  { "Process::GID", 1,
    " change_privilege " " eid " " eid= " " from_name " " grant_privilege " " re_exchange " " re_exchangeable? "
    " rid " " sid_available? "
  },
  { "Process::Status", 0,
    " == " " coredump? " " exited? " " exitstatus " " inspect " " pid " " signaled? " " stopped? " " stopsig "
    " success? " " termsig " " to_i " " to_s "
  },
  { "Process::Status", 1,
    " wait "
  },
  { "Process::Sys", 1,
    " getegid " " geteuid " " getgid " " getuid " " issetugid " " setegid " " seteuid " " setgid " " setregid "
    " setresgid " " setresuid " " setreuid " " setrgid " " setruid " " setuid "
  },
  { "Process::UID", 1,
    " change_privilege " " eid " " eid= " " from_name " " grant_privilege " " re_exchange " " re_exchangeable? "
    " rid " " sid_available? "
  },
  { "Process::Waiter", 0,
    " pid "
  },
  { "Random", 0,
    " == " " initialize_copy " " left " " marshal_dump " " marshal_load " " state "
  },
  { "Random", 1,
    " bytes " " new_seed " " rand " " seed " " srand " " urandom "
  },
  { "Random::Formatter", 0,
    " rand " " random_number "
  },
  { "Range", 0,
    " == " " === " " begin " " cover? " " end " " eql? " " exclude_end? " " hash " " initialize "
    " initialize_copy " " inspect " " last " " overlap? " " size " " to_s "
  },
  { "Rational", 0,
    " * " " ** " " + " " - " " -@ " " / " " <=> " " == " " abs " " ceil " " coerce " " denominator " " fdiv "
    " floor " " hash " " inspect " " magnitude " " negative? " " numerator " " positive? " " quo "
    " rationalize " " round " " to_f " " to_i " " to_r " " to_s " " truncate "
  },
  { "Refinement", 0,
    " import_methods " " target "
  },
  { "Regexp", 0,
    " == " " === " " =~ " " casefold? " " encoding " " eql? " " fixed_encoding? " " hash " " initialize "
    " initialize_copy " " inspect " " match? " " named_captures " " names " " options " " source " " timeout "
    " to_s " " ~ "
  },
  { "Regexp", 1,
    " escape " " last_match " " linear_time? " " quote " " timeout " " timeout= " " try_convert "
  },
  { "Set", 0,
    " < " " << " " <= " " <=> " " == " " === " " > " " >= " " add " " add? " " clear " " compare_by_identity "
    " compare_by_identity? " " delete " " delete? " " disjoint? " " empty? " " eql? " " flatten " " hash "
    " include? " " initialize_copy " " inspect " " intersect? " " join " " length " " member? "
    " proper_subset? " " proper_superset? " " reset " " size " " subset? " " superset? " " to_a " " to_s "
  },
  { "Set", 1,
    " [] " " inherited "
  },
  { "Signal", 0,
    " list " " signame "
  },
  { "Signal", 1,
    " list " " signame "
  },
  { "SignalException", 0,
    " signo "
  },
  { "StopIteration", 0,
    " result "
  },
  { "String", 0,
    " % " " * " " + " " +@ " " -@ " " << " " <=> " " == " " === " " =~ " " [] " " []= " " append_as_bytes "
    " ascii_only? " " b " " byteindex " " byterindex " " bytesize " " byteslice " " bytesplice " " capitalize "
    " capitalize! " " casecmp " " casecmp? " " center " " chomp " " chomp! " " chop " " chop! " " chr " " clear "
    " concat " " count " " crypt " " dedup " " delete " " delete! " " delete_prefix " " delete_prefix! "
    " delete_suffix " " delete_suffix! " " downcase " " downcase! " " dump " " dup " " empty? " " encode "
    " encode! " " encoding " " end_with? " " eql? " " force_encoding " " freeze " " getbyte " " hash " " hex "
    " include? " " index " " initialize " " initialize_copy " " insert " " inspect " " intern " " length "
    " ljust " " lstrip " " lstrip! " " match? " " next " " next! " " oct " " ord " " partition " " prepend "
    " replace " " reverse " " reverse! " " rindex " " rjust " " rpartition " " rstrip " " rstrip! " " setbyte "
    " size " " slice " " slice! " " squeeze " " squeeze! " " start_with? " " strip " " strip! " " succ "
    " succ! " " sum " " swapcase " " swapcase! " " to_c " " to_f " " to_i " " to_r " " to_s " " to_str "
    " to_sym " " tr " " tr! " " tr_s " " tr_s! " " undump " " unicode_normalize " " unicode_normalize! "
    " unicode_normalized? " " unpack1 " " upcase " " upcase! " " valid_encoding? "
  },
  { "String", 1,
    " try_convert "
  },
  { "Struct", 0,
    " == " " [] " " []= " " deconstruct " " dig " " eql? " " hash " " initialize " " initialize_copy "
    " inspect " " length " " members " " size " " to_a " " to_s " " values " " values_at "
  },
  { "Symbol", 0,
    " <=> " " == " " === " " =~ " " [] " " capitalize " " casecmp " " casecmp? " " downcase " " empty? "
    " encoding " " end_with? " " inspect " " length " " match? " " name " " next " " size " " slice "
    " start_with? " " succ " " swapcase " " to_proc " " to_s " " to_sym " " upcase "
  },
  { "Symbol", 1,
    " all_symbols "
  },
  { "SystemCallError", 0,
    " errno "
  },
  { "SystemCallError", 1,
    " === "
  },
  { "SystemExit", 0,
    " status " " success? "
  },
  { "Thread", 0,
    " [] " " []= " " abort_on_exception " " abort_on_exception= " " add_trace_func " " alive? " " backtrace "
    " backtrace_locations " " exit " " group " " inspect " " join " " key? " " keys " " kill " " name " " name= "
    " native_thread_id " " pending_interrupt? " " priority " " priority= " " raise " " report_on_exception "
    " report_on_exception= " " run " " set_trace_func " " status " " stop? " " terminate " " thread_variable? "
    " thread_variable_get " " thread_variable_set " " thread_variables " " to_s " " value " " wakeup "
  },
  { "Thread", 1,
    " abort_on_exception " " abort_on_exception= " " current " " exit " " ignore_deadlock " " ignore_deadlock= "
    " kill " " list " " main " " pass " " pending_interrupt? " " report_on_exception " " report_on_exception= "
    " stop "
  },
  { "Thread::Backtrace", 1,
    " limit "
  },
  { "Thread::Backtrace::Location", 0,
    " absolute_path " " base_label " " inspect " " label " " lineno " " path " " to_s "
  },
  { "Thread::ConditionVariable", 0,
    " broadcast " " initialize " " signal " " wait "
  },
  { "Thread::Mutex", 0,
    " initialize " " lock " " locked? " " owned? " " sleep " " try_lock " " unlock "
  },
  { "ThreadGroup", 0,
    " add " " enclose " " enclosed? " " list "
  },
  { "Time", 0,
    " + " " - " " <=> " " asctime " " ceil " " ctime " " day " " deconstruct_keys " " dst? " " eql? " " floor "
    " friday? " " getgm " " getlocal " " getutc " " gmt? " " gmt_offset " " gmtime " " gmtoff " " hash " " hour "
    " initialize " " initialize_copy " " inspect " " isdst " " iso8601 " " localtime " " mday " " min " " mon "
    " monday? " " month " " nsec " " round " " saturday? " " sec " " strftime " " subsec " " sunday? "
    " thursday? " " to_a " " to_f " " to_i " " to_r " " to_s " " tuesday? " " tv_nsec " " tv_sec " " tv_usec "
    " usec " " utc " " utc? " " utc_offset " " wday " " wednesday? " " xmlschema " " yday " " year " " zone "
  },
  { "Time", 1,
    " at " " local " " now " " utc "
  },
  { "TrueClass", 0,
    " & " " === " " ^ " " inspect " " to_s " " | "
  },
  { "UnboundMethod", 0,
    " == " " arity " " bind " " clone " " dup " " eql? " " hash " " inspect " " name " " original_name "
    " owner " " parameters " " source_location " " super_method " " to_s "
  },
  { "UncaughtThrowError", 0,
    " tag " " to_s " " value "
  },
  { "Warning", 0,
    " warn "
  },
  { "Warning", 1,
    " [] " " []= " " categories "
  },
};
