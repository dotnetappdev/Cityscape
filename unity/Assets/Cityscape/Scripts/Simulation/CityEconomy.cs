using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.World;

namespace Cityscape.Simulation
{
    /// <summary>
    /// The budget. Income from taxes and produce, outgoings from upkeep, and the loans a player
    /// takes when they overreach.
    ///
    /// Tax rates are the one dial that pulls in both directions: raise them and the treasury
    /// fills while people leave, lower them and the city grows into bankruptcy.
    /// </summary>
    public sealed class CityEconomy
    {
        public int Funds { get; private set; }

        /// <summary>Per-zone tax rates, 0-0.25.</summary>
        public float ResidentialTax = 0.09f;
        public float CommercialTax = 0.09f;
        public float IndustrialTax = 0.10f;
        public float AgriculturalTax = 0.06f;

        // ---- Last-day figures, for the budget panel -------------------------------------
        public float LastIncomeResidential { get; private set; }
        public float LastIncomeCommercial { get; private set; }
        public float LastIncomeIndustrial { get; private set; }
        public float LastIncomeAgricultural { get; private set; }
        public float LastIncomeProduce { get; private set; }
        public float LastUpkeep { get; private set; }
        public float LastLoanInterest { get; private set; }

        public float LastIncome
        {
            get
            {
                return LastIncomeResidential + LastIncomeCommercial + LastIncomeIndustrial
                     + LastIncomeAgricultural + LastIncomeProduce;
            }
        }

        public float LastNet { get { return LastIncome - LastUpkeep - LastLoanInterest; } }

        // ---- Debt ---------------------------------------------------------------------
        public int LoanPrincipal { get; private set; }
        public float LoanInterestRate = 0.0004f;   // per day on the outstanding principal
        public int MaxLoan = 50000;

        /// <summary>Raised when the city cannot pay its bills.</summary>
        public event System.Action Bankrupt;

        private int _consecutiveDeficitDays;

        public CityEconomy(int startingFunds)
        {
            Funds = startingFunds;
        }

        public bool CanAfford(int amount)
        {
            return Funds >= amount;
        }

        public bool TrySpend(int amount)
        {
            if (amount <= 0) return true;
            if (Funds < amount) return false;
            Funds -= amount;
            return true;
        }

        public void Credit(int amount)
        {
            Funds += Mathf.Max(0, amount);
        }

        public void Debit(int amount)
        {
            Funds -= Mathf.Max(0, amount);
        }

        /// <summary>
        /// One day of the books. Residents pay on their homes, businesses on their jobs, and
        /// farms on what they sell - so a farming city is taxed differently from an industrial one.
        /// </summary>
        public void TickDay(float days, BuildingRegistry buildings, float averageLandValue, float happiness, float produceIncome)
        {
            LastIncomeResidential = 0f;
            LastIncomeCommercial = 0f;
            LastIncomeIndustrial = 0f;
            LastIncomeAgricultural = 0f;
            LastUpkeep = 0f;

            IReadOnlyList<BuildingInstance> all = buildings.Buildings;

            // Unhappy cities pay less tax: people dodge, leave, or simply stop trading.
            float compliance = Mathf.Lerp(0.55f, 1.05f, Mathf.Clamp01(happiness));
            float valueMultiplier = Mathf.Lerp(0.6f, 1.6f, averageLandValue);

            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null) continue;

                // Upkeep is owed even during construction - you pay for the site.
                LastUpkeep += b.Def.UpkeepPerDay * days;

                if (!b.IsComplete) continue;

                float taxable;
                switch (b.Def.GrowsIn)
                {
                    case ZoneType.ResidentialLow:
                    case ZoneType.ResidentialMedium:
                    case ZoneType.ResidentialHigh:
                        taxable = b.Occupants * 0.9f;
                        LastIncomeResidential += taxable * ResidentialTax * valueMultiplier * compliance * days;
                        break;

                    case ZoneType.CommercialLow:
                    case ZoneType.CommercialHigh:
                    case ZoneType.Office:
                        taxable = b.StaffedJobs * 1.5f;
                        LastIncomeCommercial += taxable * CommercialTax * valueMultiplier * compliance * days;
                        break;

                    case ZoneType.Industrial:
                        taxable = b.StaffedJobs * 1.35f;
                        LastIncomeIndustrial += taxable * IndustrialTax * compliance * days;
                        break;

                    default:
                        // Player-placed buildings: farms are taxed, civic buildings are not.
                        if (b.Def.Category == BuildCategory.Farming)
                        {
                            taxable = (b.StaffedJobs + b.Def.FoodProducedPerDay * 2f);
                            LastIncomeAgricultural += taxable * AgriculturalTax * compliance * days;
                        }
                        break;
                }
            }

            LastIncomeProduce = produceIncome;
            LastLoanInterest = LoanPrincipal * LoanInterestRate * days;

            float net = LastIncome - LastUpkeep - LastLoanInterest;
            Funds += Mathf.RoundToInt(net);

            if (Funds < 0)
            {
                _consecutiveDeficitDays += Mathf.CeilToInt(days);
                // Three weeks in the red before the city is declared bankrupt.
                if (_consecutiveDeficitDays > 21 && Bankrupt != null) Bankrupt();
            }
            else
            {
                _consecutiveDeficitDays = 0;
            }
        }

        /// <summary>Restores the books from a save. Last-day figures are left at zero until the
        /// first tick recomputes them, which happens within a fraction of a second.</summary>
        public void RestoreFrom(int funds, float residentialTax, float commercialTax,
                                float industrialTax, float agriculturalTax, int loanPrincipal)
        {
            Funds = funds;
            ResidentialTax = Mathf.Clamp(residentialTax, 0f, 0.25f);
            CommercialTax = Mathf.Clamp(commercialTax, 0f, 0.25f);
            IndustrialTax = Mathf.Clamp(industrialTax, 0f, 0.25f);
            AgriculturalTax = Mathf.Clamp(agriculturalTax, 0f, 0.25f);
            LoanPrincipal = Mathf.Max(0, loanPrincipal);
            _consecutiveDeficitDays = 0;
        }

        public bool TakeLoan(int amount)
        {
            amount = Mathf.Clamp(amount, 0, MaxLoan - LoanPrincipal);
            if (amount <= 0) return false;
            LoanPrincipal += amount;
            Funds += amount;
            return true;
        }

        public bool RepayLoan(int amount)
        {
            amount = Mathf.Clamp(amount, 0, Mathf.Min(LoanPrincipal, Funds));
            if (amount <= 0) return false;
            LoanPrincipal -= amount;
            Funds -= amount;
            return true;
        }

        /// <summary>
        /// How much a given tax rate dents happiness. Non-linear on purpose: the first few
        /// percent are shrugged off, the last few are resented.
        /// </summary>
        public static float TaxUnhappiness(float rate)
        {
            float over = Mathf.Max(0f, rate - 0.08f);
            return Mathf.Clamp01(over * over * 36f);
        }

        public float AverageTaxUnhappiness()
        {
            return (TaxUnhappiness(ResidentialTax) * 0.5f
                  + TaxUnhappiness(CommercialTax) * 0.25f
                  + TaxUnhappiness(IndustrialTax) * 0.15f
                  + TaxUnhappiness(AgriculturalTax) * 0.1f);
        }
    }
}
