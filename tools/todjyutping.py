#!/usr/bin/env python3
"""Toneless Jyutping for the Cantonese dictionary: syllables and hanzi pairing.

  todjyutping.py "gwongdungwaa"          split a run-together Jyutping
  todjyutping.py "廣東話" "gwong dung waa"  pair hanzi with their Jyutping

A dictionary line is `HANZI JYUTPING`, written like the Mandarin one
(todpinyin.py): one token per syllable (`nei hou`) or a run-together word
split by the syllable table. Tone digits are left out; the typed line is
plain a-z. The syllabic nasals m (唔) and ng (五) only start a word or follow
an apostrophe (`sing` is one syllable, `si'ng` two); so does a syllable that
starts with a vowel (`aa`, `oi`, `e`...).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import todpinyin  # noqa: E402

# Toneless syllables: the Jyutping readings of Unihan (kCantonese) and of the
# HKCanCor corpus, without the misspelt rare ones.
SYLLABLES = set('''
aa aai aak aan aang aap aat aau ai ak am an ang ap au baa baai baak baan baat baau bai
bak bam ban bang bat bau be bei beng bik bin bing bit biu bo bok bong bou bui buk bun
bung but caa caai caak caam caan caang caap caat caau cai cak cam can cang cap cat cau
ce cek ceng ceoi ceon ceot ci cik cim cin cing cip cit ciu co coek coeng coi cok cong
cou cuk cung cyu cyun cyut daa daai daam daan daap daat dai dak dam dan dang dap dat dau
de dei dek deng deoi deon deot dep di dik dim din ding dip dit diu do doe doek doi dok
dong dou du duk dung dut dyun dyut e ek et faa faai faan faat fai fan fat fau fe fei fek
fing fit fo fok fong fu fui fuk fun fung fut gaa gaai gaak gaam gaan gaang gaap gaat
gaau gai gam gan gang gap gat gau ge gei geng geoi gik gim gin ging gip git giu go goe
goek goeng goi gok gon gong got gou gu gui guk gun gung gwaa gwaai gwaak gwaan gwaat
gwai gwan gwang gwat gwik gwing gwo gwok gwong gyun gyut haa haai haak haam haan haang
haap haat haau hai hak ham han hang hap hat hau he hei hek heng heoi him hin hing hip
hit hiu ho hoe hoeng hoi hok hon hong hot hou huk hung hyun hyut ik jaa jaam jaang jaap
jai jam jan jap jat jau je jeng jeoi jeon ji jik jim jin jing jip jit jiu jo joek joeng
juk jung jyu jyun jyut kaa kaai kaak kaat kaau kai kak kam kan kang kap kat kau ke kei
kek keng keoi kik kim kin king kit kiu ko koek koeng koi kok kong ku kui kuk kung kut
kwaa kwaai kwaang kwai kwan kwang kwik kwok kwong kyun kyut laa laai laak laam laan
laang laap laat laau lai lak lam lan lap lat lau le lei lek leng leoi leon leot li lik
lim lin ling lip lit liu lo loe loek loeng loi lok long lou lu luk lung lyun lyut m maa
maai maak maan maang maat maau mai mak man mang mat mau me mei meng mi mik min ming mit
miu mo mok mong mou mui muk mun mung mut naa naai naam naan naap naat naau nai nam nan
nang nap nau ne nei neoi neot ng ngaa ngaai ngaak ngaam ngaan ngaang ngaat ngaau ngai
ngam ngan ngap ngat ngau ngit ngo ngoi ngok ngon ngong ngou ngung ni nik nim nin ning
nip nit niu no noek noeng noi nok nong nou nuk nung nyun o oi ok on ong ou paa paai paak
paan paang paat paau pai pan pang pat pau pe pei pek peng pik pin ping pit piu po pok
pong pou pui puk pun pung put saa saai saak saam saan saang saap saat saau sai sak sam
san sang sap sat sau se sei sek seng seoi seon seot si sik sim sin sing sip sit siu so
soe soek soeng soi sok song sou suk sung syu syun syut taa taai taam taan taap taat tai
tam tan tang tap tau tek teng teoi teon teot tik tim tin ting tip tit tiu to toi tok
tong tou tuk tung tyun tyut uk ung waa waai waak waan waang waat wai wan wang wat wik
wing wo wok wong wu wui wun wut zaa zaai zaak zaam zaan zaang zaap zaat zaau zai zak zam
zan zang zap zat zau ze zek zeng zeoi zeon zeot zi zik zim zin zing zip zit ziu zo zoek
zoeng zoi zok zong zou zuk zung zyu zyun zyut
'''.split())

VOWEL_START = set('aeiou')


def normalize(text):
    return text.lower()


def starts_word_only(syllable):
    return syllable[0] in VOWEL_START or syllable in ('m', 'ng', 'hm')


def splits(run, first=True):
    """All ways to cut a run-together Jyutping into syllables."""
    if not run:
        return [[]]
    out = []
    for n in range(1, min(6, len(run)) + 1):
        head = run[:n]
        if head in SYLLABLES and (first or not starts_word_only(head)):
            out += [[head] + rest for rest in splits(run[n:], first=False)]
    return out


def split(run):
    """The syllables of a run-together Jyutping (apostrophes mark the starts)."""
    found = []
    for part in normalize(run).split("'"):
        options = splits(part)
        if not options:
            raise ValueError(f'{run!r}: {part!r} is not Jyutping')
        if len(options) > 1:
            raise ValueError(f'{run!r} can be split {len(options)} ways: add apostrophes')
        found += options[0]
    return found


def pair(hanzi, jyutping):
    return todpinyin.pair(hanzi, jyutping, split=split, normalize=normalize)


def layout(hanzi, jyutping):
    return todpinyin.layout(hanzi, jyutping, split=split, normalize=normalize)


def main():
    if len(sys.argv) == 2:
        print(' '.join(split(sys.argv[1])))
    elif len(sys.argv) == 3:
        for ch, syl in pair(sys.argv[1], sys.argv[2]):
            print(ch, syl)
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
