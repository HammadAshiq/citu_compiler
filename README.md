# CLIP Fine-Tuning: Full Fine-Tuning vs. LoRA

Fine-tuning CLIP (`openai/clip-vit-base-patch32`) for image–text retrieval on Flickr8k, comparing **full fine-tuning** with **LoRA** and with the original pretrained model. Both methods are trained with the same manually implemented symmetric contrastive loss.

**Author:** Rana Hammad Ahmad (L1S22BSCS0129)
**Course:** Artificial Neural Network and Deep Learning, University of Central Punjab

## Repository structure

```text
CLIP-Fine-Tuning-Assignment/
├── README.md
├── requirements.txt
├── CLIP_Full_vs_LoRA.ipynb
├── reports/
│   └── report.pdf
└── results/
    ├── comparison.csv
    └── plots/
        ├── train_loss_comparison.png
        ├── val_loss_comparison.png
        ├── retrieval_comparison.png
        ├── trainable_params.png
        └── training_time.png
```

The checkpoints are too large for GitHub and are stored on Google Drive: [CLIP_Assignment/checkpoints](https://drive.google.com/drive/folders/1VfBECzJkfH12BAhuVouovQdgslzw9wUm?usp=sharing)

- `full_finetuned/` – full fine-tuned CLIP model and processor (580.6 MB)
- `clip_lora/` – LoRA adapter and processor (5.4 MB)

## Setup

| Item | Value |
|---|---|
| Dataset | Flickr8k (`intro/flickr8k`, Parquet revision), one caption per image (seed 42) |
| Splits | Image-disjoint 70 / 15 / 15; training subset limited to 1,000 pairs |
| Hardware | Google Colab, Tesla T4 |
| Batch size / Epochs | 16 / 3 |
| Optimizer | AdamW (weight decay 0.01); LR 1e-5 full, 1e-4 LoRA |
| Temperature | 0.07 (fixed) |
| LoRA | r = 8, alpha = 16, dropout = 0.1, targets `q_proj`, `v_proj` in both encoders |

## Results (test set, 1,200 images)

| Metric | Original CLIP | Full Fine-Tuning | LoRA |
|---|---:|---:|---:|
| Test loss | 1.1961 | 0.2079 | 0.2462 |
| Image-to-text R@1 | 51.75% | 53.00% | **55.17%** |
| Image-to-text R@5 | 77.83% | 80.67% | **85.42%** |
| Text-to-image R@1 | 50.42% | 53.17% | **56.00%** |
| Text-to-image R@5 | 78.67% | 80.75% | **84.25%** |
| Trainable parameters | 0 | 151,277,313 (100%) | 491,520 (0.32%) |
| Training time (s) | — | 74.14 | 70.12 |
| Checkpoint size (MB) | — | 580.6 | 5.4 |

**Key finding:** LoRA gave the best retrieval while training only 0.32% of the parameters, with a checkpoint 108× smaller. Full fine-tuning overfit the small training set: its training loss fell to 0.04 while validation loss stopped improving. See `reports/report.pdf` for the full analysis.

## How to run

1. Open `CLIP_Full_vs_LoRA.ipynb` in Google Colab and select **Runtime → Change runtime type → T4 GPU**.
2. Create `MyDrive/CLIP_Assignment/` in Google Drive (the notebook creates the subfolders).
3. Run all cells in order. The dataset loads from Hugging Face with `revision="refs/convert/parquet"`.

**Known issue:** if `get_peft_model` raises `ImportError: Found an incompatible version of torchao`, run `!pip uninstall -y torchao`, restart the session and run the cells again.
