/* LLVM's curl-for-win objects mark a few .bss$ sections as having
   contents. If MinGW ld merges them into the game's large .bss, it
   materializes nearly 100 MB of zeros in the portable executable. */
SECTIONS {
    .curlbss BLOCK(__section_alignment__) : { *(.bss$*) }
}
INSERT AFTER .bss;

